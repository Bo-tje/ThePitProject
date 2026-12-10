#include "HarmonicSampleEngineComponent.h"
#include "HarmonicStationActor.h"
#include "HarmonicConvergenceSynthComponent.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

UHarmonicSampleEngineComponent::UHarmonicSampleEngineComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UHarmonicSampleEngineComponent::BeginPlay()
{
	Super::BeginPlay();
	LoadSampleBanks();
}

void UHarmonicSampleEngineComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (int32 i = 0; i < MaxStations; ++i)
	{
		DeactivateSequencerForStation(i);
	}
	Super::EndPlay(EndPlayReason);
}

void UHarmonicSampleEngineComponent::LoadSampleBanks()
{
	if (bBanksLoaded)
	{
		return;
	}
	bBanksLoaded = true;

	static const TCHAR* NoteNames[NumArpNotes] = {
		TEXT("C2"), TEXT("Cs2"), TEXT("D2"), TEXT("Ds2"), TEXT("E2"), TEXT("F2"),
		TEXT("Fs2"), TEXT("G2"), TEXT("Gs2"), TEXT("A2"), TEXT("As2"), TEXT("B2"),
		TEXT("C3"), TEXT("Cs3"), TEXT("D3"), TEXT("Ds3"), TEXT("E3"), TEXT("F3"),
		TEXT("Fs3"), TEXT("G3"), TEXT("Gs3"), TEXT("A3"), TEXT("As3"), TEXT("B3"),
		TEXT("C4")
	};
	static constexpr int32 TierValues[NumParamTiers] = { 0, 50, 100 };

	ArpBank.SetNumZeroed(NumArpNotes * NumParamTiers * NumParamTiers);
	LoadedArpCount = 0;

	if (!ArpFolderPath.IsEmpty())
	{
		for (int32 NoteIdx = 0; NoteIdx < NumArpNotes; ++NoteIdx)
		{
			for (int32 IntTier = 0; IntTier < NumParamTiers; ++IntTier)
			{
				for (int32 RhyTier = 0; RhyTier < NumParamTiers; ++RhyTier)
				{
					const FString AssetName = FString::Printf(
						TEXT("Arp_Var1_%s_%d_%d"),
						NoteNames[NoteIdx],
						TierValues[IntTier],
						TierValues[RhyTier]);
					const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), *ArpFolderPath, *AssetName, *AssetName);
					if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *ObjectPath))
					{
						ArpBank[(NoteIdx * NumParamTiers + IntTier) * NumParamTiers + RhyTier] = Sound;
						LoadedArpCount++;
					}
				}
			}
		}
	}

	SequencerBank.SetNumZeroed(NumParamTiers * NumParamTiers * NumSeqPatterns);
	LoadedSequencerCount = 0;

	if (!SequencerFolderPath.IsEmpty())
	{
		for (int32 IntTier = 0; IntTier < NumParamTiers; ++IntTier)
		{
			for (int32 RhyTier = 0; RhyTier < NumParamTiers; ++RhyTier)
			{
				for (int32 PatternIdx = 0; PatternIdx < NumSeqPatterns; ++PatternIdx)
				{
					const FString AssetName = FString::Printf(
						TEXT("Seq_%d_%d_%d"),
						TierValues[IntTier],
						TierValues[RhyTier],
						PatternIdx);
					const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), *SequencerFolderPath, *AssetName, *AssetName);
					if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *ObjectPath))
					{
						// Keep silent crossfade tiers ticking in phase-locked sync instead of culling at 0 volume
						Sound->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
						SequencerBank[(IntTier * NumParamTiers + RhyTier) * NumSeqPatterns + PatternIdx] = Sound;
						LoadedSequencerCount++;
					}
				}
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[HarmonicSampleEngine] Loaded %d ARP samples and %d Sequencer samples."), LoadedArpCount, LoadedSequencerCount);
}

USoundBase* UHarmonicSampleEngineComponent::GetArpSound(int32 NoteIndex, int32 IntensityTier, int32 RhythmTier) const
{
	if (ArpBank.IsEmpty())
	{
		return nullptr;
	}
	const int32 FlatIdx = (FMath::Clamp(NoteIndex, 0, NumArpNotes - 1) * NumParamTiers + FMath::Clamp(IntensityTier, 0, NumParamTiers - 1)) * NumParamTiers
		+ FMath::Clamp(RhythmTier, 0, NumParamTiers - 1);
	return ArpBank.IsValidIndex(FlatIdx) ? ArpBank[FlatIdx].Get() : nullptr;
}

USoundBase* UHarmonicSampleEngineComponent::GetSequencerSound(int32 IntensityTier, int32 RhythmTier, int32 PatternIndex) const
{
	if (SequencerBank.IsEmpty())
	{
		return nullptr;
	}
	const int32 FlatIdx = (FMath::Clamp(IntensityTier, 0, NumParamTiers - 1) * NumParamTiers + FMath::Clamp(RhythmTier, 0, NumParamTiers - 1)) * NumSeqPatterns
		+ FMath::Clamp(PatternIndex, 0, NumSeqPatterns - 1);
	return SequencerBank.IsValidIndex(FlatIdx) ? SequencerBank[FlatIdx].Get() : nullptr;
}

int32 UHarmonicSampleEngineComponent::ComputeRhythmTier(int32 ActiveCrystalCount, bool bIsOverdrive)
{
	if (bIsOverdrive || ActiveCrystalCount >= 6)
	{
		return 2; // 100
	}
	return (ActiveCrystalCount >= 3) ? 1 : 0; // 50 : 0
}

float UHarmonicSampleEngineComponent::ComputeTargetIntensity01(float ConvergenceEnergy, bool bIsOverdrive)
{
	if (bIsOverdrive)
	{
		return 1.0f;
	}
	return FMath::GetMappedRangeValueClamped(FVector2D(0.45f, 1.65f), FVector2D(0.0f, 1.0f), ConvergenceEnergy);
}

int32 UHarmonicSampleEngineComponent::FrequencyHzToClampedArpNoteIndex(float FreqHz)
{
	const float SafeHz = FMath::Max(20.0f, FreqHz);
	int32 MidiNote = FMath::RoundToInt(69.0f + 12.0f * FMath::Log2(SafeHz / 440.0f));
	while (MidiNote < MinArpMidiNote) { MidiNote += 12; }
	while (MidiNote > MaxArpMidiNote) { MidiNote -= 12; }
	return FMath::Clamp(MidiNote - MinArpMidiNote, 0, NumArpNotes - 1);
}

bool UHarmonicSampleEngineComponent::ShouldMuteSynthForStation(const AHarmonicStationActor* Station) const
{
	if (!Station)
	{
		return false;
	}
	if (bEnableArpSamples && bReplaceSynthChimesWithArp && LoadedArpCount > 0 && Station->TimbreProfile == EVoiceTimbreProfile::CrystallineChime)
	{
		return true;
	}
	if (IsSequencerDrivingCrystalPulse(Station))
	{
		return true;
	}
	return false;
}

bool UHarmonicSampleEngineComponent::IsSequencerDrivingCrystalPulse(const AHarmonicStationActor* Station) const
{
	if (!Station || !bEnableSequencerSamples || !bReplaceSynthSlotWithSequencer || LoadedSequencerCount == 0 || Station->SequencerPatternIndex < 0)
	{
		return false;
	}
	return !bMonophonicSequencer || (Station->StationIndex == ActiveSequencerStationIndex);
}

void UHarmonicSampleEngineComponent::HandleSequencerEnvelopeValue(const UAudioComponent* AudioComp, const USoundWave* PlayingSoundWave, const float EnvelopeValue)
{
	if (!AudioComp)
	{
		return;
	}
	for (int32 StationIdx = 0; StationIdx < MaxStations; ++StationIdx)
	{
		FSequencerSlotState& Slot = SequencerSlots[StationIdx];
		if (!Slot.bActive)
		{
			continue;
		}
		for (int32 IntTier = 0; IntTier < NumParamTiers; ++IntTier)
		{
			if (Slot.TierComponents[IntTier].Get() == AudioComp)
			{
				Slot.TierEnvelopes[IntTier] = EnvelopeValue;
				return;
			}
		}
	}
}

void UHarmonicSampleEngineComponent::TriggerArpStep(
	const AHarmonicStationActor* Station,
	const UHarmonicConvergenceSynthComponent* Synth,
	bool bIsGhost,
	float ConvergenceEnergy,
	int32 ActiveCrystalCount,
	bool bIsOverdrive,
	float StationFadeAlpha)
{
	if (!bEnableArpSamples || LoadedArpCount == 0 || !Station || !Synth)
	{
		return;
	}
	if (Station->TimbreProfile != EVoiceTimbreProfile::CrystallineChime)
	{
		return;
	}

	const int32 StationIdx = FMath::Clamp(Station->StationIndex, 0, MaxStations - 1);
	const int32 WalkStep = ArpWalkCounters[StationIdx]++ % 4;

	// Interlocking ping-pong arpeggio across the 3 live Markov chord voices (even stations ascend, odd descend)
	static constexpr EChordVoiceRole UpPattern[4]   = { EChordVoiceRole::LowestVoice, EChordVoiceRole::MiddleVoice, EChordVoiceRole::HighestVoice, EChordVoiceRole::MiddleVoice };
	static constexpr EChordVoiceRole DownPattern[4] = { EChordVoiceRole::HighestVoice, EChordVoiceRole::MiddleVoice, EChordVoiceRole::LowestVoice, EChordVoiceRole::MiddleVoice };
	const EChordVoiceRole ArpRole = (Station->ChordVoiceRole == EChordVoiceRole::FixedPitch)
		? EChordVoiceRole::FixedPitch
		: ((StationIdx % 2 == 0) ? UpPattern[WalkStep] : DownPattern[WalkStep]);

	const float LiveFreqHz = Synth->GetChordVoiceFrequencyHz(ArpRole, Station->OctaveOffset, Station->BaseFrequencyHz);
	const int32 NoteIdx = FrequencyHzToClampedArpNoteIndex(LiveFreqHz);

	const float Intensity01 = ComputeTargetIntensity01(ConvergenceEnergy, bIsOverdrive);
	int32 IntensityTier = (Intensity01 < 0.33f) ? 0 : (Intensity01 < 0.67f) ? 1 : 2;
	if (bIsGhost)
	{
		// Multi-velocity ghost note: drop one recorded Intensity tier for genuine timbral softness
		IntensityTier = FMath::Max(0, IntensityTier - 1);
	}
	const int32 RhythmTier = ComputeRhythmTier(ActiveCrystalCount, bIsOverdrive);

	if (USoundBase* ArpSound = GetArpSound(NoteIdx, IntensityTier, RhythmTier))
	{
		const float GhostGain = bIsGhost ? 0.48f : 1.0f;
		const float Headroom = 1.0f / FMath::Sqrt(static_cast<float>(FMath::Max(1, ActiveCrystalCount)));
		const float FinalVolume = ArpSampleGain * GhostGain * FMath::Clamp(StationFadeAlpha, 0.0f, 1.0f) * Headroom * SmoothedDuckGain;
		if (FinalVolume > 0.001f)
		{
			UGameplayStatics::PlaySound2D(this, ArpSound, FinalVolume, 1.0f, 0.0f);
		}
	}
}

void UHarmonicSampleEngineComponent::StartSequencerSlotAtTime(int32 StationIndex, int32 PatternIndex, int32 RhythmTier, float StartTimeSeconds, bool bFadeIn)
{
	if (StationIndex < 0 || StationIndex >= MaxStations || PatternIndex < 0 || PatternIndex >= NumSeqPatterns)
	{
		return;
	}

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return;
	}

	FSequencerSlotState& Slot = SequencerSlots[StationIndex];
	Slot.bActive = true;
	Slot.PatternIndex = PatternIndex;
	Slot.ActiveRhythmTier = RhythmTier;
	Slot.FadeInAlpha = bFadeIn ? 0.0f : 1.0f;

	const float ClampedStart = FMath::Clamp(StartTimeSeconds, 0.0f, 3.95f);
	const float TierWeights[NumParamTiers] = {
		FMath::Clamp(1.0f - SmoothedIntensity01 * 2.0f, 0.0f, 1.0f),
		FMath::Clamp(1.0f - FMath::Abs(SmoothedIntensity01 * 2.0f - 1.0f), 0.0f, 1.0f),
		FMath::Clamp(SmoothedIntensity01 * 2.0f - 1.0f, 0.0f, 1.0f)
	};

	for (int32 IntTier = 0; IntTier < NumParamTiers; ++IntTier)
	{
		UAudioComponent* Comp = Slot.TierComponents[IntTier];
		if (!Comp)
		{
			Comp = NewObject<UAudioComponent>(OwnerActor);
			Comp->bAutoActivate = false;
			Comp->bAutoDestroy = false;
			Comp->bIsUISound = true;
			Comp->bAllowSpatialization = false;
			Comp->EnvelopeFollowerAttackTime = 10;
			Comp->EnvelopeFollowerReleaseTime = 110;
			Comp->OnAudioSingleEnvelopeValueNative.AddUObject(this, &UHarmonicSampleEngineComponent::HandleSequencerEnvelopeValue);
			Comp->SetupAttachment(this);
			Comp->RegisterComponent();
			Slot.TierComponents[IntTier] = Comp;
			ManagedSequencerComponents.Add(Comp);
		}

		if (USoundBase* SeqSound = GetSequencerSound(IntTier, RhythmTier, PatternIndex))
		{
			Comp->SetSound(SeqSound);
			const float InitialVol = FMath::Max(0.01f, SequencerSampleGain * TierWeights[IntTier]);
			Comp->SetVolumeMultiplier(bFadeIn ? InitialVol * 0.25f : InitialVol);
			Comp->Play(ClampedStart);
		}
	}
}

void UHarmonicSampleEngineComponent::ActivateSequencerForStation(
	const AHarmonicStationActor* Station,
	int32 CurrentBeatStep,
	int32 CurrentMeasureIndex,
	float MasterBPM,
	int32 ActiveCrystalCount,
	bool bIsOverdrive)
{
	if (!bEnableSequencerSamples || LoadedSequencerCount == 0 || !Station || Station->SequencerPatternIndex < 0)
	{
		return;
	}

	const int32 StationIdx = Station->StationIndex;
	if (StationIdx < 0 || StationIdx >= MaxStations)
	{
		return;
	}

	if (bMonophonicSequencer && ActiveSequencerStationIndex != INDEX_NONE && ActiveSequencerStationIndex != StationIdx)
	{
		DeactivateSequencerForStation(ActiveSequencerStationIndex);
	}
	ActiveSequencerStationIndex = StationIdx;

	const float SafeBPM = FMath::Clamp(MasterBPM, 40.0f, 240.0f);
	const float StepDurationSec = 60.0f / (SafeBPM * 4.0f);
	const int32 StepsIntoTwoBars = ((CurrentMeasureIndex & 1) * 16) + FMath::Clamp(CurrentBeatStep, 0, 15);
	const float ElapsedInLoopSec = static_cast<float>(StepsIntoTwoBars) * StepDurationSec;

	const int32 RhythmTier = ComputeRhythmTier(ActiveCrystalCount, bIsOverdrive);
	StartSequencerSlotAtTime(StationIdx, Station->SequencerPatternIndex, RhythmTier, ElapsedInLoopSec, true);
}

void UHarmonicSampleEngineComponent::DeactivateSequencerForStation(int32 StationIndex)
{
	if (StationIndex < 0 || StationIndex >= MaxStations)
	{
		return;
	}

	if (ActiveSequencerStationIndex == StationIndex)
	{
		ActiveSequencerStationIndex = INDEX_NONE;
	}

	FSequencerSlotState& Slot = SequencerSlots[StationIndex];
	Slot.bActive = false;
	Slot.PatternIndex = -1;
	Slot.EnvelopeBaseline = 0.0f;
	Slot.PulseCooldown = 0.0f;
	for (int32 IntTier = 0; IntTier < NumParamTiers; ++IntTier)
	{
		Slot.TierEnvelopes[IntTier] = 0.0f;
		if (UAudioComponent* Comp = Slot.TierComponents[IntTier])
		{
			if (Comp->IsPlaying())
			{
				Comp->FadeOut(SequencerExpireFadeSeconds, 0.0f);
			}
		}
	}
}

void UHarmonicSampleEngineComponent::HandleBeatStepForSequencers(
	int32 CurrentBeatStep,
	int32 CurrentMeasureIndex,
	float MasterBPM,
	const TArray<TObjectPtr<AHarmonicStationActor>>& Stations,
	int32 ActiveCrystalCount,
	bool bIsOverdrive)
{
	if (!bEnableSequencerSamples || LoadedSequencerCount == 0)
	{
		return;
	}

	// Each Sequencer WAV is 4.0s (2 bars at 120 BPM); re-sync cleanly on every even bar downbeat
	if (CurrentBeatStep != 0 || (CurrentMeasureIndex % 2) != 0)
	{
		return;
	}

	const int32 RhythmTier = ComputeRhythmTier(ActiveCrystalCount, bIsOverdrive);
	for (AHarmonicStationActor* Station : Stations)
	{
		if (!Station || !Station->IsCrystalActive() || Station->SequencerPatternIndex < 0)
		{
			continue;
		}
		const int32 StationIdx = Station->StationIndex;
		if (StationIdx >= 0 && StationIdx < MaxStations)
		{
			if (bMonophonicSequencer && ActiveSequencerStationIndex != INDEX_NONE && StationIdx != ActiveSequencerStationIndex)
			{
				continue;
			}
			if (bMonophonicSequencer && ActiveSequencerStationIndex == INDEX_NONE)
			{
				ActiveSequencerStationIndex = StationIdx;
			}
			StartSequencerSlotAtTime(StationIdx, Station->SequencerPatternIndex, RhythmTier, 0.0f, !SequencerSlots[StationIdx].bActive);
		}
	}
}

void UHarmonicSampleEngineComponent::UpdateSequencerCrossfades(
	float DeltaTime,
	const TArray<TObjectPtr<AHarmonicStationActor>>& Stations,
	float ConvergenceEnergy,
	int32 ActiveCrystalCount,
	bool bIsOverdrive,
	float TargetCrystalDuck)
{
	const float ClampedDuck = FMath::Clamp(TargetCrystalDuck, 0.1f, 1.0f);
	const float DuckSpeed = (ClampedDuck < SmoothedDuckGain) ? 10.0f : 3.5f;
	SmoothedDuckGain = FMath::FInterpTo(SmoothedDuckGain, ClampedDuck, DeltaTime, DuckSpeed);

	if (!bEnableSequencerSamples || LoadedSequencerCount == 0)
	{
		return;
	}

	const float TargetIntensity01 = ComputeTargetIntensity01(ConvergenceEnergy, bIsOverdrive);
	SmoothedIntensity01 = FMath::FInterpTo(SmoothedIntensity01, TargetIntensity01, DeltaTime, IntensityCrossfadeSpeed);

	// Triangular crossfade weights across the 3 recorded Intensity tiers (0 / 50 / 100)
	const float TierWeights[NumParamTiers] = {
		FMath::Clamp(1.0f - SmoothedIntensity01 * 2.0f, 0.0f, 1.0f),
		FMath::Clamp(1.0f - FMath::Abs(SmoothedIntensity01 * 2.0f - 1.0f), 0.0f, 1.0f),
		FMath::Clamp(SmoothedIntensity01 * 2.0f - 1.0f, 0.0f, 1.0f)
	};

	int32 ActiveSeqCount = 0;
	for (int32 i = 0; i < MaxStations; ++i)
	{
		if (SequencerSlots[i].bActive)
		{
			ActiveSeqCount++;
		}
	}
	if (ActiveSeqCount == 0)
	{
		return;
	}

	const float Headroom = 1.0f / FMath::Sqrt(static_cast<float>(ActiveSeqCount));

	for (AHarmonicStationActor* Station : Stations)
	{
		if (!Station)
		{
			continue;
		}
		const int32 StationIdx = Station->StationIndex;
		if (StationIdx < 0 || StationIdx >= MaxStations || !SequencerSlots[StationIdx].bActive)
		{
			continue;
		}

		FSequencerSlotState& Slot = SequencerSlots[StationIdx];
		Slot.FadeInAlpha = FMath::FInterpTo(Slot.FadeInAlpha, 1.0f, DeltaTime, 8.0f);

		const float LifespanFade = (Station->CrystalActor && Station->IsCrystalActive())
			? FMath::Clamp(Station->CrystalActor->RemainingLifespan / 6.0f, 0.0f, 1.0f)
			: 0.0f;
		const float SlotMasterGain = SequencerSampleGain * LifespanFade * Slot.FadeInAlpha * Headroom * SmoothedDuckGain;

		for (int32 IntTier = 0; IntTier < NumParamTiers; ++IntTier)
		{
			if (UAudioComponent* Comp = Slot.TierComponents[IntTier])
			{
				if (Comp->IsPlaying())
				{
					Comp->SetVolumeMultiplier(SlotMasterGain * TierWeights[IntTier]);
				}
			}
		}

		// Audio-reactive crystal pulse: fire on actual Sequencer WAV transients instead of the old synth step mask
		if (IsSequencerDrivingCrystalPulse(Station) && Station->CrystalActor && Station->IsCrystalActive())
		{
			const float LiveEnv =
				Slot.TierEnvelopes[0] * TierWeights[0] +
				Slot.TierEnvelopes[1] * TierWeights[1] +
				Slot.TierEnvelopes[2] * TierWeights[2];

			Slot.PulseCooldown = FMath::Max(0.0f, Slot.PulseCooldown - DeltaTime);
			const float TriggerFloor = FMath::Max(SequencerPulseThreshold, Slot.EnvelopeBaseline * 1.45f);
			if (Slot.PulseCooldown <= 0.0f && LiveEnv >= TriggerFloor)
			{
				const float PulseStrength = FMath::GetMappedRangeValueClamped(
					FVector2D(SequencerPulseThreshold, SequencerPulseThreshold * 4.5f),
					FVector2D(0.95f, 1.65f),
					LiveEnv);
				Station->CrystalActor->TriggerBeatPulse(PulseStrength);
				Slot.PulseCooldown = 0.09f;
			}
			Slot.EnvelopeBaseline = FMath::FInterpTo(Slot.EnvelopeBaseline, LiveEnv, DeltaTime, 7.0f);
		}
	}
}
