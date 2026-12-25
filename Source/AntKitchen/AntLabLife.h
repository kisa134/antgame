#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;

/** v15.15: the traces of life in the flat "Двушка": a carpet on the wall, tulle, pipes, laundry, switches, stains (-AntNoHome: without). */
namespace AntLabLife
{
	void Build(AActor* Owner, USceneComponent* Root);
}
