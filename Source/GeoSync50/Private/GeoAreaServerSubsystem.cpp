#include "GeoAreaServerSubsystem.h"

#include "Dom/JsonObject.h"
#include "GeoSyncLog.h"
#include "GeoSyncSettings.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

void UGeoAreaServerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	BaseUrl = UGeoSyncSettings::Get().AreaServerUrl;
	FParse::Value(FCommandLine::Get(), TEXT("-AreaServerUrl="), BaseUrl);
	BaseUrl.RemoveFromEnd(TEXT("/"));
}

void UGeoAreaServerSubsystem::Send(const FString& Verb, const FString& Path, const FString& Body,
	TFunction<void(const FGeoAreaResult&, TSharedPtr<FJsonObject>)> Done)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(Verb);
	Request->SetURL(BaseUrl + Path);
	Request->SetTimeout(10.f);
	Request->SetHeader(TEXT("Accept"), TEXT("application/json"));
	if (!Body.IsEmpty())
	{
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json; charset=utf-8"));
		Request->SetContentAsString(Body);
	}
	TWeakObjectPtr<UGeoAreaServerSubsystem> WeakThis(this);
	Request->OnProcessRequestComplete().BindLambda(
		[WeakThis, Done = MoveTemp(Done), Verb, Path](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			if (!WeakThis.IsValid())
			{
				return;
			}
			FGeoAreaResult Result;
			TSharedPtr<FJsonObject> Json;
			if (bConnected && Response.IsValid())
			{
				Result.Code = Response->GetResponseCode();
				const FString Text = Response->GetContentAsString();
				if (!Text.IsEmpty())
				{
					TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
					FJsonSerializer::Deserialize(Reader, Json);
				}
				if (!Result.Ok() && !Result.NotModified() && Json.IsValid())
				{
					const TSharedPtr<FJsonObject>* Detail = nullptr;
					if (Json->TryGetObjectField(TEXT("detail"), Detail) && Detail && Detail->IsValid())
					{
						(*Detail)->TryGetStringField(TEXT("code"), Result.ErrorCode);
						(*Detail)->TryGetStringField(TEXT("message"), Result.Message);
					}
				}
			}
			if (!Result.Ok() && !Result.NotModified())
			{
				UE_LOG(LogGeoSync, Log, TEXT("AreaServer: %s %s -> %d %s"), *Verb, *Path, Result.Code, *Result.ErrorCode);
			}
			Done(Result, Json);
		});
	Request->ProcessRequest();
}

void UGeoAreaServerSubsystem::FetchList(int32 IfRev, FListDone Done)
{
	const FString Path = IfRev >= 0 ? FString::Printf(TEXT("/areas?if_rev=%d"), IfRev) : FString(TEXT("/areas"));
	Send(TEXT("GET"), Path, FString(), [Done = MoveTemp(Done)](const FGeoAreaResult& Result, TSharedPtr<FJsonObject> Json)
	{
		TArray<FGeoTrainingArea> Items;
		int32 ListRev = -1;
		if (Result.Ok() && Json.IsValid())
		{
			Json->TryGetNumberField(TEXT("list_rev"), ListRev);
			const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
			if (Json->TryGetArrayField(TEXT("items"), Array))
			{
				for (const TSharedPtr<FJsonValue>& Value : *Array)
				{
					FGeoTrainingArea Area;
					if (FGeoTrainingArea::FromJson(Value->AsObject(), Area))
					{
						Items.Add(MoveTemp(Area));
					}
				}
			}
		}
		Done(Result, ListRev, Items);
	});
}

static FString ToJsonString(const TSharedRef<FJsonObject>& Obj)
{
	FString Out;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Obj, Writer);
	return Out;
}

static void ItemDone(const UGeoAreaServerSubsystem::FItemDone& Done, const FGeoAreaResult& Result, const TSharedPtr<FJsonObject>& Json)
{
	FGeoTrainingArea Area;
	if (Result.Ok())
	{
		FGeoTrainingArea::FromJson(Json, Area);
	}
	Done(Result, Area);
}

void UGeoAreaServerSubsystem::Create(const FGeoTrainingArea& Draft, FItemDone Done)
{
	Send(TEXT("POST"), TEXT("/areas"), ToJsonString(Draft.ToCreateJson()),
		[Done = MoveTemp(Done)](const FGeoAreaResult& Result, TSharedPtr<FJsonObject> Json) { ItemDone(Done, Result, Json); });
}

void UGeoAreaServerSubsystem::RenameArea(const FString& Id, const FString& NewName, int32 Rev, FItemDone Done)
{
	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("name"), NewName);
	Body->SetNumberField(TEXT("rev"), Rev);
	Send(TEXT("PATCH"), TEXT("/areas/") + FGenericPlatformHttp::UrlEncode(Id), ToJsonString(Body),
		[Done = MoveTemp(Done)](const FGeoAreaResult& Result, TSharedPtr<FJsonObject> Json) { ItemDone(Done, Result, Json); });
}

void UGeoAreaServerSubsystem::Delete(const FString& Id, int32 Rev, FDone Done)
{
	Send(TEXT("DELETE"), FString::Printf(TEXT("/areas/%s?rev=%d"), *FGenericPlatformHttp::UrlEncode(Id), Rev), FString(),
		[Done = MoveTemp(Done)](const FGeoAreaResult& Result, TSharedPtr<FJsonObject>) { Done(Result); });
}
