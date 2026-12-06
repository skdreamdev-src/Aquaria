#pragma once

#include "CoreMinimal.h"

/**
 * Two-step confirmation for destructive actions (UI spec section 10): the first request arms an
 * action, and only a second request for the same action, at least MinDelaySeconds and at most
 * TimeoutSeconds later, carries it out. A repeat sooner than MinDelaySeconds (the second half of
 * a double-click) is ignored and leaves the action armed. Requesting any other action re-arms for
 * that one instead. Times are real seconds (the panel passes FPlatformTime::Seconds()), so
 * confirmation does not depend on the simulation speed.
 */
struct FAquariaConfirmGate
{
	double TimeoutSeconds = 5.0;
	double MinDelaySeconds = 0.4;

	/** True if the action should run now; false if this request only armed it (or came too soon to confirm it). */
	bool Request(const FString& ActionKey, double NowSeconds)
	{
		if (IsArmed(ActionKey, NowSeconds))
		{
			if (NowSeconds - ArmedAtSeconds < MinDelaySeconds)
			{
				// Too soon to be a deliberate second click: stay armed, timed from the first click.
				return false;
			}
			Reset();
			return true;
		}
		ArmedKey = ActionKey;
		ArmedAtSeconds = NowSeconds;
		return false;
	}

	/** True while ActionKey waits for its confirming second request. */
	bool IsArmed(const FString& ActionKey, double NowSeconds) const
	{
		return !ArmedKey.IsEmpty() && ArmedKey == ActionKey && NowSeconds >= ArmedAtSeconds && NowSeconds - ArmedAtSeconds <= TimeoutSeconds;
	}

	/** True while any action waits for its confirming second request. */
	bool IsAnyArmed(double NowSeconds) const
	{
		return !ArmedKey.IsEmpty() && NowSeconds >= ArmedAtSeconds && NowSeconds - ArmedAtSeconds <= TimeoutSeconds;
	}

	void Reset()
	{
		ArmedKey.Reset();
		ArmedAtSeconds = 0.0;
	}

private:
	FString ArmedKey;
	double ArmedAtSeconds = 0.0;
};
