#pragma once

#include "CoreMinimal.h"
#include "RetroViewChannel.generated.h"

/**
 * View channels: which renders a retro light participates in. Ordinary
 * cameras (and any scene capture that isn't a URetroSceneCapture2D) always
 * render the MainView channel; a URetroSceneCapture2D renders whichever
 * channels its own mask selects. A light and a view see each other when
 * their masks overlap — so a light with MainView cleared exists only for
 * captures that ask for its channel (night-vision IR lamps, thermal
 * emitters, security-camera-only lights, ...).
 */
UENUM(BlueprintType, meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class ERetroViewChannel : uint8
{
	None     = 0 UMETA(Hidden),
	/** Every ordinary camera / viewport. */
	MainView = 1 << 0,
	Channel1 = 1 << 1,
	Channel2 = 1 << 2,
	Channel3 = 1 << 3,
	Channel4 = 1 << 4,
	Channel5 = 1 << 5,
	Channel6 = 1 << 6,
	Channel7 = 1 << 7,
};
ENUM_CLASS_FLAGS(ERetroViewChannel)

namespace RetroViewChannels
{
	inline constexpr int32 MainView = static_cast<int32>(ERetroViewChannel::MainView);
}
