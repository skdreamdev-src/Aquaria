#pragma once

#include "CoreMinimal.h"

/**
 * Editor bookkeeping behind AAquariaTankActor's ids: the ids of tanks deleted in an editor world
 * this session, which a paste takes back (cut-paste and Move to Level move a tank by copying its
 * text, deleting it and pasting the text), and for each id the levels whose files may still hold
 * a tank with it. The module registers the hooks that keep those lists:
 * - a level stops holding the tank when its package is saved without it (or, with one file per
 *   actor, when saving is about to delete the tank's own file; a tank pasted back into the level
 *   gets a package of its own, so it does not keep the deleted tank's file, and a tank deleted
 *   from a package of its own that was never written leaves no file holding it at all);
 * - a level that leaves the editor before that (its map closes, or the Levels panel removes it;
 *   hiding a sublevel is not leaving), or that a reload of its package replaces, still holds the
 *   tank on disk: it is lost, the id is forgotten, and a later paste of the tank's text makes a
 *   copy.
 * Loading a level file that holds a tank with the id forgets the id too, and a lost level whose
 * file it is takes the loaded level as its place (AAquariaTankActor::PostLoad); the loaded level
 * counts only while it is in an editor world, so one loaded only as an asset stays lost. Loading
 * an old revision for a revision-control diff does neither. Implemented in AquariaTankActor.cpp.
 */
namespace AquariaTankIdentity
{
	/** Registers the editor hooks (module startup); does nothing outside the editor. */
	void StartupEditorHooks();

	/** Removes the hooks (module shutdown). */
	void ShutdownEditorHooks();

#if WITH_EDITOR
	/**
	 * Whether the id is released: a paste of a tank with it takes the tank back as moved, unless a
	 * live tank in the world it is pasted into uses the id (then the paste makes a copy). Tests.
	 */
	bool IsReleased(const FGuid& TankId);
#endif
}
