#include "GeoAreaRectangle.h"

#include "GeoAreaEditorInterfaces.h"
#include "GeoMgrsLibrary.h"

#define LOCTEXT_NAMESPACE "GeoAreaEditor"

namespace
{
	constexpr double MetersPerKm = 1000.0;
	constexpr double KmDecimals = 10.0;  // sizes are shown to 0.1 km

	/** Kilometres rounded to one decimal, as shown. */
	FText Km(double Meters)
	{
		return FText::AsNumber(FMath::RoundToDouble(Meters / MetersPerKm * KmDecimals) / KmDecimals);
	}
}

bool FGeoAreaRectangle::IsDrag(const FVector2D& FromPx, const FVector2D& ToPx) const
{
	return (ToPx - FromPx).GetAbs().GetMin() >= Rules.MinDragPx;
}

FGeoRectMeasure FGeoAreaRectangle::Measure(const FVector2D& FromPx, const FVector2D& ToPx) const
{
	const FVector2D Mid = (FromPx + ToPx) * 0.5;
	const FVector2D Lo(FMath::Min(FromPx.X, ToPx.X), FMath::Min(FromPx.Y, ToPx.Y));
	const FVector2D Hi(FMath::Max(FromPx.X, ToPx.X), FMath::Max(FromPx.Y, ToPx.Y));
	// The four corners and the middle of each side: enough to bound it on a curved, tilted ground.
	const FVector2D Outline[] = {
		Lo, FVector2D(Mid.X, Lo.Y), FVector2D(Hi.X, Lo.Y), FVector2D(Hi.X, Mid.Y),
		Hi, FVector2D(Mid.X, Hi.Y), FVector2D(Lo.X, Hi.Y), FVector2D(Lo.X, Mid.Y)};

	FGeoRectMeasure Out;
	bool bOnGlobe = Projector.PixelToGeo(Mid, Out.Center);
	Out.Bounds = FGeoBounds::Empty();
	for (const FVector2D& Px : Outline)
	{
		FGeoLatLon At;
		bOnGlobe = bOnGlobe && Projector.PixelToGeo(Px, At);
		Out.Bounds.Include(At);
	}
	if (!bOnGlobe)
	{
		Out.Fit = EGeoRectFit::OffGlobe;
		return Out;
	}
	if (Out.Bounds.East - Out.Bounds.West > Rules.MaxLongitudeSpan || Out.Bounds.South < Rules.MinLatitude || Out.Bounds.North > Rules.MaxLatitude)
	{
		Out.Fit = EGeoRectFit::BadPlace;
		return Out;
	}
	GeoEllipsoid::SizeOf(Out.Bounds, Out.Center.Lat, Out.NorthSouthM, Out.EastWestM);
	Out.Fit = FMath::Min(Out.NorthSouthM, Out.EastWestM) < Rules.MinSideM ? EGeoRectFit::TooSmall
		: FMath::Max(Out.NorthSouthM, Out.EastWestM) > Rules.MaxSideM ? EGeoRectFit::TooBig
		: EGeoRectFit::Ok;
	return Out;
}

FText FGeoAreaRectangle::MinKm() const
{
	return FText::AsNumber(Rules.MinSideM / MetersPerKm);
}

FText FGeoAreaRectangle::MaxKm() const
{
	return FText::AsNumber(Rules.MaxSideM / MetersPerKm);
}

FText FGeoAreaRectangle::SizeText(const FGeoRectMeasure& Measure) const
{
	return FText::Format(LOCTEXT("SizeKm", "{0} × {1} km"), Km(Measure.EastWestM), Km(Measure.NorthSouthM));
}

FText FGeoAreaRectangle::LiveLabel(const FGeoRectMeasure& Measure) const
{
	switch (Measure.Fit)
	{
	case EGeoRectFit::OffGlobe: return LOCTEXT("SizeOffGlobe", "지구 밖까지 그렸습니다");
	case EGeoRectFit::BadPlace: return LOCTEXT("SizeBadPlace", "이 위치에는 만들 수 없습니다");
	case EGeoRectFit::TooSmall: return FText::Format(LOCTEXT("SizeSmall", "{0}  ·  너무 작음 (한 변 {1} km 이상)"), SizeText(Measure), MinKm());
	case EGeoRectFit::TooBig: return FText::Format(LOCTEXT("SizeBig", "{0}  ·  너무 큼 (한 변 {1} km 이하)"), SizeText(Measure), MaxKm());
	default: return SizeText(Measure);
	}
}

FText FGeoAreaRectangle::RangeHint() const
{
	return FText::Format(LOCTEXT("SizeHint", "한 변 {0}~{1} km"), MinKm(), MaxKm());
}

FText FGeoAreaRectangle::DrawHint() const
{
	return FText::Format(LOCTEXT("DragHint", "드래그해 사각형을 그리세요 · 한 변 {0}~{1} km"), MinKm(), MaxKm());
}

FText FGeoAreaRectangle::Refusal(const FGeoRectMeasure& Measure) const
{
	switch (Measure.Fit)
	{
	case EGeoRectFit::OffGlobe: return LOCTEXT("OffGlobe", "지구 위에서 그려 주세요.");
	case EGeoRectFit::BadPlace: return LOCTEXT("BadPlace", "이 위치에는 훈련지역을 만들 수 없습니다.");
	case EGeoRectFit::TooSmall:
		return FText::Format(LOCTEXT("TooSmall", "너무 작습니다: 지금 {0} × {1} km. 한 변이 {2} km 이상이어야 합니다. 더 크게 그리거나 휠로 멀어진 뒤 그려 주세요."),
			Km(Measure.EastWestM), Km(Measure.NorthSouthM), MinKm());
	case EGeoRectFit::TooBig:
		return FText::Format(LOCTEXT("TooBig", "너무 큽니다: 지금 {0} × {1} km. 한 변이 {2} km 이하여야 합니다. 더 작게 그리거나 휠로 가까이 간 뒤 그려 주세요."),
			Km(Measure.EastWestM), Km(Measure.NorthSouthM), MaxKm());
	default: return FText::GetEmpty();
	}
}

bool FGeoAreaRectangle::Place(const FGeoRectMeasure& Measure, FGeoAreaPlacement& Out) const
{
	Out.Mgrs = UGeoMgrsLibrary::LonLatToMgrs(Measure.Center.Lon, Measure.Center.Lat, Rules.MgrsDigits);
	if (Out.Mgrs.IsEmpty() || !UGeoMgrsLibrary::MgrsToLonLat(Out.Mgrs, Out.Center.Lon, Out.Center.Lat))
	{
		return false;
	}
	Out.Bounds = Measure.Bounds;
	Out.Bounds.Include(Out.Center);
	return true;
}

#undef LOCTEXT_NAMESPACE
