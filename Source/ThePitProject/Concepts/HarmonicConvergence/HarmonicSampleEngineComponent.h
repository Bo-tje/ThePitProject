#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "HarmonicConvergenceTypes.h"
#include "HarmonicSampleEngineComponent.generated.h"

class USoundBase;
class UAudioComponent;
class AHarmonicStationActor;
class UHarmonicConvergenceSynthComponent;

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class THEPITPROJECT_API UHarmonicSampleEngineComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UHarmonicSampleEngineComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// --- Sample Library Paths ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples")
	FString ArpFolderPath = TEXT("/Game/Stems/ARP");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples")
	FString SequencerFolderPath = TEXT("/Game/Stems/Sequencer");

	// --- ARP Controls ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples|ARP")
	bool bEnableArpSamples = true;

	// When true, CrystallineChime stations play Noah's multisampled ARP instead of the procedural chime synth
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples|ARP")
	bool bReplaceSynthChimesWithArp = true;

	// Playback gain multiplier for ARP samples (compensates for quiet -28 dBFS WAV headroom while preserving 0/50/100 dynamics)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples|ARP", meta = (ClampMin = "0.0", ClampMax = "12.0"))
	float ArpSampleGain = 3.2f;

	// --- Sequencer Controls ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples|Sequencer")
	bool bEnableSequencerSamples = true;

	// When true, stations with a SequencerPatternIndex >= 0 mute their procedural rhythmic slot so the Sequencer loop owns the groove
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples|Sequencer")
	bool bReplaceSynthSlotWithSequencer = true;

	// When true, only the most recently activated Sequencer crystal plays (smoothly crossfading out the previous one instead of stacking loops)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples|Sequencer")
	bool bMonophonicSequencer = true;

	// Playback gain multiplier for Sequencer loops (compensates for quiet -25 dBFS WAV headroom)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples|Sequencer", meta = (ClampMin = "0.0", ClampMax = "12.0"))
	float SequencerSampleGain = 2.8f;

	// Smoothing speed for real-time 0 / 50 / 100 Intensity crossfading on active Sequencer loops
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples|Sequencer", meta = (ClampMin = "0.5", ClampMax = "20.0"))
	float IntensityCrossfadeSpeed = 4.0f;

	// Fade-out duration when a Sequencer crystal expires
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples|Sequencer", meta = (ClampMin = "0.05", ClampMax = "3.0"))
	float SequencerExpireFadeSeconds = 0.35f;

	// Minimum raw WAV envelope amplitude required to fire an audio-reactive crystal beat pulse on Sequencer stations
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harmonics|Samples|Sequencer", meta = (ClampMin = "0.001", ClampMax = "0.25"))
	float SequencerPulseThreshold = 0.012f;

	// --- Runtime API (called by AHarmonicConvergenceAudioManager) ---
	void LoadSampleBanks();

	bool ShouldMuteSynthForStation(const AHarmonicStationActor* Station) const;
	bool IsSequencerDrivingCrystalPulse(const AHarmonicStationActor* Station) const;

	// Triggers a multisampled C2..C4 ARP note walking across the active Markov chord voices
	void TriggerArpStep(
		const AHarmonicStationActor* Station,
		const UHarmonicConvergenceSynthComponent* Synth,
		bool bIsGhost,
		float ConvergenceEnergy,
		int32 ActiveCrystalCount,
		bool bIsOverdrive,
		float StationFadeAlpha);

	// Starts a phase-locked 3-tier (Intensity 0/50/100) Sequencer loop aligned to the current 2-bar beat clock
	void ActivateSequencerForStation(
		const AHarmonicStationActor* Station,
		int32 CurrentBeatStep,
		int32 CurrentMeasureIndex,
		float MasterBPM,
		int32 ActiveCrystalCount,
		bool bIsOverdrive);

	void DeactivateSequencerForStation(int32 StationIndex);

	// Re-syncs active Sequencer loops on 2-bar boundaries and updates smooth 3-tier Intensity crossfades
	void UpdateSequencerCrossfades(
		float DeltaTime,
		const TArray<TObjectPtr<AHarmonicStationActor>>& Stations,
		float ConvergenceEnergy,
		int32 ActiveCrystalCount,
		bool bIsOverdrive,
		float TargetCrystalDuck = 1.0f);

	void HandleBeatStepForSequencers(
		int32 CurrentBeatStep,
		int32 CurrentMeasureIndex,
		float MasterBPM,
		const TArray<TObjectPtr<AHarmonicStationActor>>& Stations,
		int32 ActiveCrystalCount,
		bool bIsOverdrive);

	UFUNCTION(BlueprintPure, Category = "Harmonics|Samples")
	int32 GetLoadedArpSampleCount() const { return LoadedArpCount; }

	UFUNCTION(BlueprintPure, Category = "Harmonics|Samples")
	int32 GetLoadedSequencerSampleCount() const { return LoadedSequencerCount; }

private:
	static constexpr int32 NumArpNotes = 25;         // C2 (MIDI 36) .. C4 (MIDI 60)
	static constexpr int32 MinArpMidiNote = 36;      // C2
	static constexpr int32 MaxArpMidiNote = 60;      // C4
	static constexpr int32 NumParamTiers = 3;        // 0, 50, 100
	static constexpr int32 NumSeqPatterns = 16;      // 0..15
	static constexpr int32 MaxStations = 24;

	struct FSequencerSlotState
	{
		bool bActive = false;
		int32 PatternIndex = -1;
		int32 ActiveRhythmTier = 0;
		float FadeInAlpha = 1.0f;
		float TierEnvelopes[NumParamTiers] = { 0.0f, 0.0f, 0.0f };
		float EnvelopeBaseline = 0.0f;
		float PulseCooldown = 0.0f;
		TObjectPtr<UAudioComponent> TierComponents[NumParamTiers] = { nullptr, nullptr, nullptr };
	};

	USoundBase* GetArpSound(int32 NoteIndex, int32 IntensityTier, int32 RhythmTier) const;
	USoundBase* GetSequencerSound(int32 IntensityTier, int32 RhythmTier, int32 PatternIndex) const;
	void StartSequencerSlotAtTime(int32 StationIndex, int32 PatternIndex, int32 RhythmTier, float StartTimeSeconds, bool bFadeIn);
	void HandleSequencerEnvelopeValue(const UAudioComponent* AudioComp, const class USoundWave* PlayingSoundWave, const float EnvelopeValue);

	static int32 ComputeRhythmTier(int32 ActiveCrystalCount, bool bIsOverdrive);
	static float ComputeTargetIntensity01(float ConvergenceEnergy, bool bIsOverdrive);
	static int32 FrequencyHzToClampedArpNoteIndex(float FreqHz);

	// Flat O(1) lookup tables kept alive by UPROPERTY for GC safety
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> ArpBank;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> SequencerBank;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> ManagedSequencerComponents;

	FSequencerSlotState SequencerSlots[MaxStations];
	int32 ActiveSequencerStationIndex = INDEX_NONE;
	int32 ArpWalkCounters[MaxStations] = {};
	float SmoothedIntensity01 = 0.0f;
	float SmoothedDuckGain = 1.0f;
	int32 LoadedArpCount = 0;
	int32 LoadedSequencerCount = 0;
	bool bBanksLoaded = false;
};
