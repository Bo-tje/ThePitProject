#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HarmonicConvergenceTypes.h"
#include "HarmonicCrystalActor.h"
#include "HarmonicStationActor.generated.h"

class USceneComponent;
class UNiagaraSystem;
class UNiagaraComponent;
class AHarmonicStationActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnStationPressedChanged, AHarmonicStationActor*, Station, bool, bPressed);

UCLASS(Blueprintable, BlueprintType)
class THEPITPROJECT_API AHarmonicStationActor : public AActor
{
	GENERATED_BODY()

public:
	AHarmonicStationActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station|Components")
	TObjectPtr<USceneComponent> StationRoot;

	// --- Station Configuration ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config", meta = (ClampMin = "0", ClampMax = "23"))
	int32 StationIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config")
	FName ChannelName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config")
	FLinearColor StreamColor = FLinearColor(0.0f, 0.9f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config")
	EVoiceTimbreProfile TimbreProfile = EVoiceTimbreProfile::SubBassPad;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config")
	EChordVoiceRole ChordVoiceRole = EChordVoiceRole::LowestVoice;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config", meta = (ClampMin = "0", ClampMax = "4"))
	int32 OctaveOffset = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config")
	float BaseFrequencyHz = 261.63f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float PanPosition = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config")
	int32 RhythmicPatternMask = 0x1111;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config", meta = (InlineEditConditionToggle))
	bool bOverrideVariationChance = false;

	// Chance (0..1) per beat step to play a softer ghost note instead of a full accent (never skips beats)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config", meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "bOverrideVariationChance"))
	float VariationChance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config", meta = (InlineEditConditionToggle))
	bool bOverrideSequencerPattern = false;

	// Sequencer stem pattern index (0..15 for Seq_*_0..15, or -1 to disable Sequencer loop on this station)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config", meta = (ClampMin = "-1", ClampMax = "15", EditCondition = "bOverrideSequencerPattern"))
	int32 SequencerPatternIndex = -1;

	// Linked AHarmonicCrystalActor in the scene
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config")
	TObjectPtr<AHarmonicCrystalActor> CrystalActor = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config")
	TObjectPtr<UNiagaraSystem> StationBeamSystem = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Config")
	bool bAutoAssignAudioProfile = true;

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Station|Config")
	void ApplyDefaultPresetForIndex();

	// --- Custom Overrides (Managed by AHarmonicConvergenceAudioManager unless enabled) ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Custom Overrides")
	bool bUseCustomSpawnRate = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Custom Overrides", meta = (ClampMin = "0.0", EditCondition = "bUseCustomSpawnRate"))
	float SpawnRate = 250.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Custom Overrides", meta = (ClampMin = "0.0", EditCondition = "bUseCustomSpawnRate"))
	float MaxSpawnRate = 750.0f;

	// Fraction of SpawnRate used as the trickle rate while crystal is active
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station|Custom Overrides", meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "bUseCustomSpawnRate"))
	float TrickleSpawnMultiplier = 0.20f;

	// Vortex forces synced from AudioManager
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station|Behavior")
	float VortexForce = 1500.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station|Behavior")
	float TrickleVortexForce = 400.0f;

	// Maximum press duration to register as a "Tap to Cut" deactivation on an already-active crystal (synced from AudioManager)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station|Behavior")
	float TapCutMaxDurationSeconds = 0.40f;

	// --- Runtime State ---
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station|Runtime")
	bool bIsPressed = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station|Runtime")
	float LastPressTimestamp = 0.0f;

	UPROPERTY(BlueprintAssignable, Category = "Station|Events")
	FOnStationPressedChanged OnStationPressedChanged;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> BeamComponent;

	UFUNCTION(BlueprintCallable, Category = "Station")
	void SetPressed(bool bNewPressed);

	UFUNCTION(BlueprintPure, Category = "Station")
	FVector GetCrystalWorldLocation() const;

	UFUNCTION(BlueprintPure, Category = "Station")
	float GetChargeProgress() const { return CrystalActor ? CrystalActor->ChargeProgress : 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Station")
	bool IsCrystalActive() const { return CrystalActor && CrystalActor->bIsActive; }

	void UpdateBeam();

private:
	UFUNCTION()
	void HandleOSCButtonPressed(FName InChannel);

	UFUNCTION()
	void HandleOSCButtonReleased(FName InChannel);
};
