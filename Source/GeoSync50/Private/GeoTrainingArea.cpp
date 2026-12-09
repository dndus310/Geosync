#include "GeoTrainingArea.h"

#include "Dom/JsonObject.h"

bool FGeoTrainingArea::FromJson(const TSharedPtr<FJsonObject>& Obj, FGeoTrainingArea& Out)
{
	if (!Obj.IsValid() || !Obj->TryGetStringField(TEXT("id"), Out.Id) || !Obj->TryGetStringField(TEXT("name"), Out.Name))
	{
		return false;
	}
	Obj->TryGetStringField(TEXT("author"), Out.Author);
	Obj->TryGetStringField(TEXT("created_at"), Out.CreatedAt);
	Obj->TryGetStringField(TEXT("updated_at"), Out.UpdatedAt);
	Obj->TryGetStringField(TEXT("mgrs"), Out.Mgrs);
	Obj->TryGetNumberField(TEXT("center_lat"), Out.CenterLat);
	Obj->TryGetNumberField(TEXT("center_lon"), Out.CenterLon);
	Obj->TryGetNumberField(TEXT("rev"), Out.Rev);
	const TSharedPtr<FJsonObject>* Bounds = nullptr;
	if (Obj->TryGetObjectField(TEXT("bounds"), Bounds) && Bounds && Bounds->IsValid())
	{
		(*Bounds)->TryGetNumberField(TEXT("south"), Out.South);
		(*Bounds)->TryGetNumberField(TEXT("west"), Out.West);
		(*Bounds)->TryGetNumberField(TEXT("north"), Out.North);
		(*Bounds)->TryGetNumberField(TEXT("east"), Out.East);
	}
	Out.bDraft = false;
	Out.bHasLocation = true;
	Out.LocalId.Reset();
	return true;
}

TSharedRef<FJsonObject> FGeoTrainingArea::ToCreateJson() const
{
	TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("name"), Name);
	Obj->SetStringField(TEXT("author"), Author);
	Obj->SetNumberField(TEXT("center_lat"), CenterLat);
	Obj->SetNumberField(TEXT("center_lon"), CenterLon);
	Obj->SetStringField(TEXT("mgrs"), Mgrs);
	TSharedRef<FJsonObject> Bounds = MakeShared<FJsonObject>();
	Bounds->SetNumberField(TEXT("south"), South);
	Bounds->SetNumberField(TEXT("west"), West);
	Bounds->SetNumberField(TEXT("north"), North);
	Bounds->SetNumberField(TEXT("east"), East);
	Obj->SetObjectField(TEXT("bounds"), Bounds);
	return Obj;
}

FString FGeoTrainingArea::NameKey(const FString& Name)
{
	return Name.TrimStartAndEnd().ToLower();
}
