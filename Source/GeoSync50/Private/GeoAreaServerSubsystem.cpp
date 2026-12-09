#include "GeoAreaServerSubsystem.h"

#include "Dom/JsonObject.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "GeoAreaEditorSettings.h"
#include "GeoCommandLine.h"
#include "GeoSyncLog.h"
#include "GeoSyncSettings.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

/** The REST contract of Tools/AreaServer (main.py). */
namespace GeoAreaRest
{
	const TCHAR* const Get = TEXT("GET");
	const TCHAR* const Post = TEXT("POST");
	const TCHAR* const Patch = TEXT("PATCH");
	const TCHAR* const Delete = TEXT("DELETE");

	const TCHAR* const Areas = TEXT("/areas");
	const TCHAR* const IfRevQuery = TEXT("if_rev");
	const TCHAR* const RevQuery = TEXT("rev");

	const TCHAR* const JsonType = TEXT("application/json");
	const TCHAR* const JsonBodyType = TEXT("application/json; charset=utf-8");

	constexpr int32 NotModified = 304;
	constexpr int32 NotFound = 404;

	namespace Field
	{
		const TCHAR* const ListRev = TEXT("list_rev");
		const TCHAR* const Items = TEXT("items");
		const TCHAR* const Id = TEXT("id");
		const TCHAR* const Name = TEXT("name");
		const TCHAR* const Author = TEXT("author");
		const TCHAR* const CreatedAt = TEXT("created_at");
		const TCHAR* const UpdatedAt = TEXT("updated_at");
		const TCHAR* const Mgrs = TEXT("mgrs");
		const TCHAR* const CenterLat = TEXT("center_lat");
		const TCHAR* const CenterLon = TEXT("center_lon");
		const TCHAR* const Rev = TEXT("rev");
		const TCHAR* const Bounds = TEXT("bounds");
		const TCHAR* const South = TEXT("south");
		const TCHAR* const West = TEXT("west");
		const TCHAR* const North = TEXT("north");
		const TCHAR* const East = TEXT("east");
		const TCHAR* const Detail = TEXT("detail");
		const TCHAR* const Code = TEXT("code");
		const TCHAR* const Message = TEXT("message");
	}

	/** {"detail":{"code":...}} values. */
	EGeoAreaError ErrorOf(int32 Status, const FString& Code)
	{
		static const TMap<FString, EGeoAreaError> ByCode = {
			{TEXT("name_taken"), EGeoAreaError::NameTaken},
			{TEXT("stale"), EGeoAreaError::Stale},
			{TEXT("not_found"), EGeoAreaError::NotFound},
		};
		if (const EGeoAreaError* Known = ByCode.Find(Code))
		{
			return *Known;
		}
		return Status == NotFound ? EGeoAreaError::NotFound : EGeoAreaError::Other;
	}

	FString ItemPath(const FString& Id)
	{
		return FString(Areas) + TEXT("/") + FGenericPlatformHttp::UrlEncode(Id);
	}

	bool ReadArea(const TSharedPtr<FJsonObject>& Obj, FGeoTrainingArea& Out)
	{
		if (!Obj.IsValid() || !Obj->TryGetStringField(Field::Id, Out.Id) || !Obj->TryGetStringField(Field::Name, Out.Name))
		{
			return false;
		}
		Obj->TryGetStringField(Field::Author, Out.Author);
		Obj->TryGetStringField(Field::CreatedAt, Out.CreatedAt);
		Obj->TryGetStringField(Field::UpdatedAt, Out.UpdatedAt);
		Obj->TryGetStringField(Field::Mgrs, Out.Mgrs);
		Obj->TryGetNumberField(Field::CenterLat, Out.CenterLat);
		Obj->TryGetNumberField(Field::CenterLon, Out.CenterLon);
		Obj->TryGetNumberField(Field::Rev, Out.Rev);
		const TSharedPtr<FJsonObject>* Bounds = nullptr;
		if (Obj->TryGetObjectField(Field::Bounds, Bounds) && Bounds && Bounds->IsValid())
		{
			(*Bounds)->TryGetNumberField(Field::South, Out.South);
			(*Bounds)->TryGetNumberField(Field::West, Out.West);
			(*Bounds)->TryGetNumberField(Field::North, Out.North);
			(*Bounds)->TryGetNumberField(Field::East, Out.East);
		}
		Out.bDraft = false;
		Out.bHasLocation = true;
		Out.LocalId.Reset();
		return true;
	}

	TSharedRef<FJsonObject> CreateBody(const FGeoTrainingArea& Area)
	{
		TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(Field::Name, Area.Name);
		Obj->SetStringField(Field::Author, Area.Author);
		Obj->SetNumberField(Field::CenterLat, Area.CenterLat);
		Obj->SetNumberField(Field::CenterLon, Area.CenterLon);
		Obj->SetStringField(Field::Mgrs, Area.Mgrs);
		TSharedRef<FJsonObject> Bounds = MakeShared<FJsonObject>();
		Bounds->SetNumberField(Field::South, Area.South);
		Bounds->SetNumberField(Field::West, Area.West);
		Bounds->SetNumberField(Field::North, Area.North);
		Bounds->SetNumberField(Field::East, Area.East);
		Obj->SetObjectField(Field::Bounds, Bounds);
		return Obj;
	}

	FString ToText(const TSharedRef<FJsonObject>& Obj)
	{
		FString Out;
		FJsonSerializer::Serialize(Obj, TJsonWriterFactory<>::Create(&Out));
		return Out;
	}

	/** Status and error body of an answer (none: no connection). */
	FGeoAreaResult ReadResult(const FHttpResponsePtr& Response, bool bConnected, TSharedPtr<FJsonObject>& OutJson)
	{
		FGeoAreaResult Result;
		if (!bConnected || !Response.IsValid())
		{
			Result.Error = EGeoAreaError::NoConnection;
			return Result;
		}
		Result.Code = Response->GetResponseCode();
		const FString Text = Response->GetContentAsString();
		if (!Text.IsEmpty())
		{
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), OutJson);
		}
		if (Result.Code == NotModified)
		{
			Result.bNotModified = true;
		}
		else if (!EHttpResponseCodes::IsOk(Result.Code))
		{
			FString Code;
			const TSharedPtr<FJsonObject>* Detail = nullptr;
			if (OutJson.IsValid() && OutJson->TryGetObjectField(Field::Detail, Detail) && Detail && Detail->IsValid())
			{
				(*Detail)->TryGetStringField(Field::Code, Code);
				(*Detail)->TryGetStringField(Field::Message, Result.Message);
			}
			Result.Error = ErrorOf(Result.Code, Code);
		}
		return Result;
	}

	void FinishItem(const IGeoAreaRepository::FItemDone& Done, const FGeoAreaResult& Result, const TSharedPtr<FJsonObject>& Json)
	{
		FGeoTrainingArea Area;
		if (Result.Ok())
		{
			ReadArea(Json, Area);
		}
		Done(Result, Area);
	}
}

void UGeoAreaServerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	BaseUrl = FGeoCommandLine::Get(GeoAreaEditorOptions::ServerUrl, UGeoSyncSettings::Get().AreaServerUrl);
	BaseUrl.RemoveFromEnd(TEXT("/"));
}

void UGeoAreaServerSubsystem::Send(const TCHAR* Verb, const FString& Path, const FString& Body, FJsonDone Done)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(Verb);
	Request->SetURL(BaseUrl + Path);
	Request->SetTimeout(UGeoAreaEditorSettings::Get().Timing.RequestTimeoutSeconds);
	Request->SetHeader(TEXT("Accept"), GeoAreaRest::JsonType);
	if (!Body.IsEmpty())
	{
		Request->SetHeader(TEXT("Content-Type"), GeoAreaRest::JsonBodyType);
		Request->SetContentAsString(Body);
	}
	TWeakObjectPtr<UGeoAreaServerSubsystem> WeakThis(this);
	Request->OnProcessRequestComplete().BindLambda(
		[WeakThis, Done = MoveTemp(Done), VerbText = FString(Verb), Path](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			if (!WeakThis.IsValid())
			{
				return;
			}
			TSharedPtr<FJsonObject> Json;
			const FGeoAreaResult Result = GeoAreaRest::ReadResult(Response, bConnected, Json);
			if (!Result.Ok() && !Result.NotModified())
			{
				UE_LOG(LogGeoSync, Log, TEXT("AreaServer: %s %s -> %d %s"), *VerbText, *Path, Result.Code, *Result.Message);
			}
			Done(Result, Json);
		});
	Request->ProcessRequest();
}

void UGeoAreaServerSubsystem::FetchList(int32 IfRev, FListDone Done)
{
	const FString Path = IfRev >= 0 ? FString::Printf(TEXT("%s?%s=%d"), GeoAreaRest::Areas, GeoAreaRest::IfRevQuery, IfRev) : FString(GeoAreaRest::Areas);
	Send(GeoAreaRest::Get, Path, FString(), [Done = MoveTemp(Done)](const FGeoAreaResult& Result, TSharedPtr<FJsonObject> Json)
	{
		TArray<FGeoTrainingArea> Items;
		int32 ListRev = -1;
		if (Result.Ok() && Json.IsValid())
		{
			Json->TryGetNumberField(GeoAreaRest::Field::ListRev, ListRev);
			const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
			if (Json->TryGetArrayField(GeoAreaRest::Field::Items, Array))
			{
				for (const TSharedPtr<FJsonValue>& Value : *Array)
				{
					FGeoTrainingArea Area;
					if (GeoAreaRest::ReadArea(Value->AsObject(), Area))
					{
						Items.Add(MoveTemp(Area));
					}
				}
			}
		}
		Done(Result, ListRev, Items);
	});
}

void UGeoAreaServerSubsystem::Create(const FGeoTrainingArea& Draft, FItemDone Done)
{
	Send(GeoAreaRest::Post, GeoAreaRest::Areas, GeoAreaRest::ToText(GeoAreaRest::CreateBody(Draft)),
		[Done = MoveTemp(Done)](const FGeoAreaResult& Result, TSharedPtr<FJsonObject> Json) { GeoAreaRest::FinishItem(Done, Result, Json); });
}

void UGeoAreaServerSubsystem::Rename(const FString& Id, const FString& NewName, int32 Rev, FItemDone Done)
{
	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(GeoAreaRest::Field::Name, NewName);
	Body->SetNumberField(GeoAreaRest::Field::Rev, Rev);
	Send(GeoAreaRest::Patch, GeoAreaRest::ItemPath(Id), GeoAreaRest::ToText(Body),
		[Done = MoveTemp(Done)](const FGeoAreaResult& Result, TSharedPtr<FJsonObject> Json) { GeoAreaRest::FinishItem(Done, Result, Json); });
}

void UGeoAreaServerSubsystem::Delete(const FString& Id, int32 Rev, FDone Done)
{
	Send(GeoAreaRest::Delete, FString::Printf(TEXT("%s?%s=%d"), *GeoAreaRest::ItemPath(Id), GeoAreaRest::RevQuery, Rev), FString(),
		[Done = MoveTemp(Done)](const FGeoAreaResult& Result, TSharedPtr<FJsonObject>) { Done(Result); });
}
