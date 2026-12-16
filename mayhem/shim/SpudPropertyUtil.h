// Stand-in for Source/SPUD/Public/SpudPropertyUtil.h, which needs UObject reflection (FProperty,
// UClass, AActor) and so the real engine. SpudData.cpp only uses it in FSpudClassDef::MatchesRuntimeClass,
// which the save-file reader never calls; these declarations let SpudData.cpp compile unmodified.
#pragma once
#include "CoreMinimal.h"
#include "SpudData.h"

namespace SpudPropertyUtil
{
	FString GetClassName(const UClass* Class);
	bool StoredClassDefMatchesRuntime(const FSpudClassDef& ClassDef, const UClass* RuntimeClass, const FSpudClassMetadata& Meta);
}
