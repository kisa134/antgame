// v15.13: the picture as a cheap camera on a real person would give it: a wide lens that bends the edges, one window for all the light, corners
// that go dark, windows that burn out, colours as they are and no candy. -AntOldLook: the picture before it; [L] in the game switches it.
#pragma once
#include "CoreMinimal.h"

class UWorld;

namespace AntLook
{
	bool Real();
	/** Local: the other picture (the lights follow within a second). */
	void Toggle(UWorld* W);
	/** Local: the grade over everything else, once a world. */
	void Setup(UWorld* W);
	/** 0 day, 1 evening, 2 night: by lamplight the sensor is not pushed and is balanced for the bulbs. */
	void Tod(int32 Index);
	/** Bumped at every switch: whoever sets lights compares it with what he last saw. */
	int32 Stamp();
}
