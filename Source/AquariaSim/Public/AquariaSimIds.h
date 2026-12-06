#pragma once

#include "CoreMinimal.h"

/**
 * Stable identifiers for persistent simulation entities.
 *
 * Child entities built from authoring data (a tank's filter, its media slots, its starting fish)
 * get ids derived from their parent's id and a name, so the same tank always produces the same
 * child ids. Save identity never depends on array order alone: the name says what the child is
 * (a media slot's medium, a fish's species), and the index only counts earlier children with the
 * same name, so reordering a filter model's slots or a tank's stocking keeps the ids.
 */
namespace AquariaIds
{
	/**
	 * Derives a child id from ParentId, a name and an index. The same inputs always give the same
	 * id; different inputs give different ids. Returns an invalid id if ParentId is invalid.
	 */
	AQUARIASIM_API FGuid Derive(const FGuid& ParentId, FStringView Name, int32 Index = 0);
}
