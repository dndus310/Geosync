#include "GeoGlobeOverlayPainter.h"

#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "GeoAreaEditorInterfaces.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr double HalfTurnDeg = 180.0;
	constexpr int32 SidesOfBox = 4;
	const FName LabelBrush(TEXT("WhiteBrush"));
}

void FGeoGlobeOverlayPainter::GroundLine(int32 Layer, int32 Count, TFunctionRef<FGeoLatLon(int32)> PointAt, const FLinearColor& Color, float Thickness) const
{
	TArray<FVector2D> Run;
	auto Flush = [&]()
	{
		if (Run.Num() >= 2)
		{
			FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Run, ESlateDrawEffect::None, Color, true, Thickness);
		}
		Run.Reset();
	};
	for (int32 I = 0; I <= Count; ++I)
	{
		FVector2D Px;
		if (Projector.GeoToPixel(PointAt(I), Px) && FMath::IsFinite(Px.X) && FMath::IsFinite(Px.Y)
			&& FMath::Abs(Px.X) < MaxPixelCoordinate && FMath::Abs(Px.Y) < MaxPixelCoordinate)
		{
			Run.Add(Px / ViewportScale);
		}
		else
		{
			Flush();
		}
	}
	Flush();
}

void FGeoGlobeOverlayPainter::Grid(int32 Layer, const FGeoGlobeGridStyle& Style, const FGeoLatLon& LookAt, double CameraAltitudeM) const
{
	const bool bFine = CameraAltitudeM < Style.FineBelowM;
	const double Step = bFine ? Style.FineStepDeg : Style.CoarseStepDeg;
	const double MidLat = FMath::RoundToDouble(LookAt.Lat / Step) * Step;
	const double MidLon = FMath::RoundToDouble(LookAt.Lon / Step) * Step;
	// Fine: a patch around the camera. Coarse: the whole globe.
	const double South = bFine ? FMath::Max(-Style.LatitudeLimitDeg, MidLat - Style.FineSpanDeg / 2) : -Style.LatitudeLimitDeg;
	const double North = bFine ? FMath::Min(Style.LatitudeLimitDeg, MidLat + Style.FineSpanDeg / 2) : Style.LatitudeLimitDeg;
	const double West = bFine ? MidLon - Style.FineSpanDeg : -HalfTurnDeg;
	const double East = bFine ? MidLon + Style.FineSpanDeg : HalfTurnDeg;
	const int32 Samples = FMath::Max(Style.SamplesPerLine, 1);

	const double FirstParallel = bFine ? South : FMath::Max(-Style.LatitudeLimitDeg, MidLat - HalfTurnDeg / 2);
	const double LastParallel = bFine ? North : FMath::Min(Style.LatitudeLimitDeg, MidLat + HalfTurnDeg / 2);
	for (double Lat = FirstParallel; Lat <= LastParallel; Lat += Step)
	{
		GroundLine(Layer, Samples, [&](int32 I) { return FGeoLatLon{Lat, West + (East - West) * I / Samples}; }, Style.Color, Style.Thickness);
	}
	for (double Lon = West; Lon < East; Lon += Step)
	{
		GroundLine(Layer, Samples, [&](int32 I) { return FGeoLatLon{South + (North - South) * I / Samples, Lon}; }, Style.Color, Style.Thickness);
	}
}

void FGeoGlobeOverlayPainter::Bounds(int32 Layer, const FGeoBounds& Box, int32 StepsPerSide, const FLinearColor& Color, float Thickness) const
{
	const int32 PerSide = FMath::Max(StepsPerSide, 1);
	const int32 Count = PerSide * SidesOfBox;
	GroundLine(Layer, Count, [&](int32 I)
	{
		// Around the box: south edge eastwards, east edge northwards, north edge westwards, west edge southwards.
		const int32 Side = FMath::Min(I / PerSide, SidesOfBox - 1);
		const double Along = double(I - Side * PerSide) / PerSide;
		switch (Side)
		{
		case 0: return FGeoLatLon{Box.South, FMath::Lerp(Box.West, Box.East, Along)};
		case 1: return FGeoLatLon{FMath::Lerp(Box.South, Box.North, Along), Box.East};
		case 2: return FGeoLatLon{Box.North, FMath::Lerp(Box.East, Box.West, Along)};
		default: return FGeoLatLon{FMath::Lerp(Box.North, Box.South, Along), Box.West};
		}
	}, Color, Thickness);
}

void FGeoGlobeOverlayPainter::ScreenBox(int32 Layer, const FVector2D& FromPx, const FVector2D& ToPx, const FLinearColor& Color, float Thickness) const
{
	const FVector2D Lo = FVector2D::Min(FromPx, ToPx) / ViewportScale;
	const FVector2D Hi = FVector2D::Max(FromPx, ToPx) / ViewportScale;
	const TArray<FVector2D> Outline = {Lo, FVector2D(Hi.X, Lo.Y), Hi, FVector2D(Lo.X, Hi.Y), Lo};
	FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Outline, ESlateDrawEffect::None, Color, true, Thickness);
}

void FGeoGlobeOverlayPainter::Label(int32 Layer, const FText& Text, const FSlateFontInfo& Font, const FVector2D& FromPx, const FVector2D& ToPx,
	float RightLimit, const FLinearColor& TextColor, const FGeoAreaEditorStyle& Style) const
{
	const FVector2D Corner = FVector2D::Max(FromPx, ToPx) / ViewportScale;
	const FVector2D TextSize = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
	const FVector2D Local = Geometry.GetLocalSize();
	FVector2D At = Corner + Style.SizeLabelOffset;
	At.X = FMath::Min(At.X, FMath::Min<double>(RightLimit, Local.X) - TextSize.X - Style.SizeLabelScreenMargin.X);
	At.Y = FMath::Min(At.Y, Local.Y - TextSize.Y - Style.SizeLabelScreenMargin.Y);
	FSlateDrawElement::MakeBox(Elements, Layer,
		Geometry.ToPaintGeometry(TextSize + Style.SizeLabelPadding * 2.0, FSlateLayoutTransform(At - Style.SizeLabelPadding)),
		FCoreStyle::Get().GetBrush(LabelBrush), ESlateDrawEffect::None, Style.SizeLabelBackground);
	FSlateDrawElement::MakeText(Elements, Layer + 1, Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(At)),
		Text, Font, ESlateDrawEffect::None, TextColor);
}
