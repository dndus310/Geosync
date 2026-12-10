#pragma once

#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

/**
 * The one way the game reads its command line. Options are written "-name" (a switch) or "-name=value".
 * Option names live next to the feature that owns them (GeoAreaEditorOptions, GeoPlayOptions, ...), never as
 * string literals at the place of use.
 */
struct FGeoCommandLine
{
	/** -name */
	static bool Has(const TCHAR* Name)
	{
		return FParse::Param(FCommandLine::Get(), Name);
	}

	/** -name=value into Out; Out keeps its value (the default) when the option is absent. Returns whether it was given. */
	static bool Read(const TCHAR* Name, FString& Out)
	{
		// The whole value up to the next space: values such as "name,lat,lon" or "a|b" keep their separators.
		return FParse::Value(FCommandLine::Get(), *Match(Name), Out, false);
	}

	template <typename T>
	static bool Read(const TCHAR* Name, T& Out)
	{
		return FParse::Value(FCommandLine::Get(), *Match(Name), Out);
	}

	/** -name or -name=value: a switch that may carry a value (Out keeps its default for the bare switch). */
	template <typename T>
	static bool HasOrRead(const TCHAR* Name, T& Out)
	{
		return Read(Name, Out) || Has(Name);
	}

	/** The option's value, or Default when it is absent. */
	template <typename T>
	static T Get(const TCHAR* Name, T Default)
	{
		Read(Name, Default);
		return Default;
	}

	/** "-name=value" split at Separator into exactly Count parts; false (Out untouched) when absent or malformed. */
	static bool ReadParts(const TCHAR* Name, const TCHAR* Separator, int32 Count, TArray<FString>& Out)
	{
		FString Value;
		TArray<FString> Parts;
		if (!Read(Name, Value) || Value.ParseIntoArray(Parts, Separator, false) != Count)
		{
			return false;
		}
		Out = MoveTemp(Parts);
		return true;
	}

private:
	static FString Match(const TCHAR* Name)
	{
		return FString::Printf(TEXT("-%s="), Name);
	}
};

/** Engine console commands the game issues itself. */
namespace GeoConsoleCommands
{
	inline const TCHAR* const Quit = TEXT("quit");
}
