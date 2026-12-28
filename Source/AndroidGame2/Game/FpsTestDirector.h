#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FpsTestDirector.generated.h"

/**
 * Development aid (tools/fps-test.sh): "-lakeshots -fpstest" looks at a few fixed views of the Lake by itself, on the phone
 * too, switches one thing at a time (settings, groups of things drawn, renderer switches) and logs for each how long a
 * frame takes and which part of the phone it waits for ("[fpstest]" lines), then quits. Saves nothing.
 */
UCLASS(NotPlaceable)
class ANDROIDGAME2_API AFpsTestDirector : public AActor
{
	GENERATED_BODY()

public:
	AFpsTestDirector();
	virtual void Tick(float DeltaSeconds) override;

	static bool IsRequested();

private:
	struct FVariant
	{
		FString Name;
		bool bHighest = false;            // settings: all HIGHEST, else all as low as they go
		uint8 Resolution = 0;             // EResolution
		bool bAdaptive = false;
		TArray<FString> HideMaterials;    // things whose material's name contains one of these aren't drawn
		TArray<TPair<FString, FString>> CVars;
	};

	void MakeVariants();
	void SetView(int32 View);
	void Apply(const FVariant& V);
	void Undo();

	TArray<FVariant> Variants;
	TArray<TWeakObjectPtr<class UPrimitiveComponent>> Hidden;
	TArray<TPair<FString, FString>> OldCVars;
	FVector Home = FVector::ZeroVector;
	FRotator LookAt = FRotator::ZeroRotator;
	float Time = -8.f; // the world settles first
	int32 View = 0;
	int32 Variant = -1;
	int32 Frames = 0;
	double Seconds = 0.0, GameMs = 0.0, RenderMs = 0.0, RhiMs = 0.0, GpuMs = 0.0;
};
