#include "AquariaSimIds.h"

FGuid AquariaIds::Derive(const FGuid& ParentId, FStringView Name, int32 Index)
{
	if (!ParentId.IsValid())
	{
		return FGuid();
	}
	const FString Path = FString::Printf(TEXT("aquaria/%s/%s/%d"),
		*ParentId.ToString(EGuidFormats::DigitsWithHyphensLower), *FString(Name), Index);
	return FGuid::NewDeterministicGuid(Path);
}
