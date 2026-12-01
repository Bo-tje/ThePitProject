#if WITH_EDITOR

#include "InputManagerSubSystem.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Framework/Docking/TabManager.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/AppStyle.h"

namespace PitButtonSimulator
{
	static const FName TabId(TEXT("PitButtonSimulator"));
	constexpr int32 TotalButtons = 24;
	constexpr float TapCutSeconds = 0.12f;
	constexpr float ChargeLockSeconds = 2.15f;

	static FName MakePlayerChannel(int32 PlayerNum)
	{
		return FName(*FString::Printf(TEXT("player%d"), PlayerNum));
	}

	static UWorld* GetActivePIEWorld()
	{
		if (!GEditor)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEditor->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE && Context.World())
			{
				return Context.World();
			}
		}
		return nullptr;
	}

	static UInputManagerSubSystem* GetPIEInputSubsystem()
	{
		if (UWorld* World = GetActivePIEWorld())
		{
			if (UGameInstance* GameInstance = World->GetGameInstance())
			{
				return GameInstance->GetSubsystem<UInputManagerSubSystem>();
			}
		}
		return nullptr;
	}

	class SPitButtonSimulatorWidget : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPitButtonSimulatorWidget) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			static const TCHAR* UnitLabels[6] = {
				TEXT("U1 Bass"),
				TEXT("U2 Groove"),
				TEXT("U3 Chimes"),
				TEXT("U4 Pads"),
				TEXT("U5 Sweeps"),
				TEXT("U6 Shimmer")
			};

			TSharedRef<SVerticalBox> RootBox = SNew(SVerticalBox);

			// Header: PIE status + Hold/Toggle mode switch
			RootBox->AddSlot()
			.AutoHeight()
			.Padding(6.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text_Lambda([]()
					{
						return GetPIEInputSubsystem()
							? FText::FromString(TEXT("PIE Active — sending directly to UInputManagerSubSystem"))
							: FText::FromString(TEXT("Start PIE or Simulate to test buttons"));
					})
					.ColorAndOpacity_Lambda([]()
					{
						return GetPIEInputSubsystem()
							? FSlateColor(FLinearColor(0.25f, 0.95f, 0.45f))
							: FSlateColor(FLinearColor(1.0f, 0.75f, 0.25f));
					})
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([this]() { return bToggleMode ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState NewState) { bToggleMode = (NewState == ECheckBoxState::Checked); })
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("Toggle Mode")))
						.ToolTipText(FText::FromString(TEXT("Unchecked: Hold to press, release to let go.\nChecked: Click once to hold, click again to release.")))
					]
				]
			];

			RootBox->AddSlot().AutoHeight().Padding(4.0f, 2.0f) [ SNew(SSeparator) ];

			// 6 Units x 4 Buttons = 24 stations
			for (int32 UnitIdx = 0; UnitIdx < 6; ++UnitIdx)
			{
				TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);

				Row->AddSlot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(4.0f, 0.0f, 8.0f, 0.0f)
				[
					SNew(SBox)
					.WidthOverride(78.0f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(UnitLabels[UnitIdx]))
					]
				];

				for (int32 LocalBtn = 0; LocalBtn < 4; ++LocalBtn)
				{
					const int32 PlayerNum = UnitIdx * 4 + LocalBtn + 1;
					Row->AddSlot()
					.FillWidth(1.0f)
					.Padding(2.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(FMargin(4.0f, 8.0f))
						.ButtonColorAndOpacity_Lambda([PlayerNum]()
						{
							if (UInputManagerSubSystem* Input = GetPIEInputSubsystem())
							{
								if (Input->IsInputActive(MakePlayerChannel(PlayerNum)))
								{
									return FSlateColor(FLinearColor(0.15f, 0.85f, 0.40f));
								}
							}
							return FSlateColor(FLinearColor(0.22f, 0.22f, 0.24f));
						})
						.OnPressed_Lambda([this, PlayerNum]() { HandleButtonPressed(PlayerNum); })
						.OnReleased_Lambda([this, PlayerNum]() { HandleButtonReleased(PlayerNum); })
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("P%d"), PlayerNum)))
						]
					];
				}

				RootBox->AddSlot()
				.AutoHeight()
				.Padding(4.0f, 2.0f)
				[
					Row
				];
			}

			RootBox->AddSlot().AutoHeight().Padding(4.0f, 6.0f) [ SNew(SSeparator) ];

			// Modal Presets (mirrors test_convergence.py)
			RootBox->AddSlot()
			.AutoHeight()
			.Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2.0f)
				[ MakePresetButton(TEXT("Dorian"), { 1, 3, 5, 6 }) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2.0f)
				[ MakePresetButton(TEXT("Aeolian"), { 11, 13, 14, 15 }) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2.0f)
				[ MakePresetButton(TEXT("Lydian"), { 9, 10, 18, 21 }) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2.0f)
				[ MakePresetButton(TEXT("Ionian"), { 1, 5, 9, 13, 18, 21 }) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2.0f)
				[ MakePresetButton(TEXT("Shockwave"), { 1, 13 }) ]
			];

			// Utility controls
			RootBox->AddSlot()
			.AutoHeight()
			.Padding(6.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2.0f)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.OnClicked_Lambda([this]() { TriggerTapCutAll(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("Tap-Cut All")))
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2.0f)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.OnClicked_Lambda([this]() { ReleaseAll(); return FReply::Handled(); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("Release All")))
					]
				]
			];

			ChildSlot
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					RootBox
				]
			];
		}

	private:
		bool bToggleMode = false;
		FTimerHandle PresetTimerHandle;

		TSharedRef<SWidget> MakePresetButton(const TCHAR* Label, TArray<int32> Stations)
		{
			return SNew(SButton)
				.HAlign(HAlign_Center)
				.OnClicked_Lambda([this, Stations]()
				{
					TriggerPreset(Stations);
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(Label))
				];
		}

		void HandleButtonPressed(int32 PlayerNum)
		{
			UInputManagerSubSystem* Input = GetPIEInputSubsystem();
			if (!Input)
			{
				return;
			}
			const FName Channel = MakePlayerChannel(PlayerNum);
			if (bToggleMode)
			{
				Input->SetInputValue(Channel, Input->IsInputActive(Channel) ? 0.0f : 1.0f);
			}
			else
			{
				Input->SetInputValue(Channel, 1.0f);
			}
		}

		void HandleButtonReleased(int32 PlayerNum)
		{
			if (bToggleMode)
			{
				return;
			}
			if (UInputManagerSubSystem* Input = GetPIEInputSubsystem())
			{
				Input->SetInputValue(MakePlayerChannel(PlayerNum), 0.0f);
			}
		}

		void CancelPendingPreset()
		{
			if (UWorld* World = GetActivePIEWorld())
			{
				World->GetTimerManager().ClearTimer(PresetTimerHandle);
			}
		}

		void ReleaseAll()
		{
			CancelPendingPreset();
			if (UInputManagerSubSystem* Input = GetPIEInputSubsystem())
			{
				for (int32 i = 1; i <= TotalButtons; ++i)
				{
					Input->SetInputValue(MakePlayerChannel(i), 0.0f);
				}
			}
		}

		void TriggerTapCutAll()
		{
			UWorld* World = GetActivePIEWorld();
			UInputManagerSubSystem* Input = GetPIEInputSubsystem();
			if (!World || !Input)
			{
				return;
			}

			CancelPendingPreset();
			for (int32 i = 1; i <= TotalButtons; ++i)
			{
				Input->SetInputValue(MakePlayerChannel(i), 1.0f);
			}

			World->GetTimerManager().SetTimer(
				PresetTimerHandle,
				FTimerDelegate::CreateLambda([]()
				{
					if (UInputManagerSubSystem* DelayedInput = GetPIEInputSubsystem())
					{
						for (int32 i = 1; i <= TotalButtons; ++i)
						{
							DelayedInput->SetInputValue(MakePlayerChannel(i), 0.0f);
						}
					}
				}),
				TapCutSeconds,
				false);
		}

		void TriggerPreset(const TArray<int32>& Stations)
		{
			UWorld* World = GetActivePIEWorld();
			UInputManagerSubSystem* Input = GetPIEInputSubsystem();
			if (!World || !Input)
			{
				return;
			}

			CancelPendingPreset();

			// Step 1: Tap-cut all 24 crystals to clear active loops
			for (int32 i = 1; i <= TotalButtons; ++i)
			{
				Input->SetInputValue(MakePlayerChannel(i), 1.0f);
			}

			TWeakPtr<SPitButtonSimulatorWidget> WeakSelf = SharedThis(this);
			World->GetTimerManager().SetTimer(
				PresetTimerHandle,
				FTimerDelegate::CreateLambda([WeakSelf, Stations]()
				{
					UWorld* StepWorld = GetActivePIEWorld();
					UInputManagerSubSystem* StepInput = GetPIEInputSubsystem();
					if (!StepWorld || !StepInput)
					{
						return;
					}
					for (int32 i = 1; i <= TotalButtons; ++i)
					{
						StepInput->SetInputValue(MakePlayerChannel(i), 0.0f);
					}

					// Step 2: Hold preset stations after a short pause
					TSharedPtr<SPitButtonSimulatorWidget> Self = WeakSelf.Pin();
					if (!Self)
					{
						return;
					}
					StepWorld->GetTimerManager().SetTimer(
						Self->PresetTimerHandle,
						FTimerDelegate::CreateLambda([WeakSelf, Stations]()
						{
							UWorld* HoldWorld = GetActivePIEWorld();
							UInputManagerSubSystem* HoldInput = GetPIEInputSubsystem();
							if (!HoldWorld || !HoldInput)
							{
								return;
							}
							for (int32 StationId : Stations)
							{
								HoldInput->SetInputValue(MakePlayerChannel(StationId), 1.0f);
							}

							// Step 3: Release after ChargeLockSeconds to lock in crystals
							TSharedPtr<SPitButtonSimulatorWidget> InnerSelf = WeakSelf.Pin();
							if (!InnerSelf)
							{
								return;
							}
							HoldWorld->GetTimerManager().SetTimer(
								InnerSelf->PresetTimerHandle,
								FTimerDelegate::CreateLambda([Stations]()
								{
									if (UInputManagerSubSystem* ReleaseInput = GetPIEInputSubsystem())
									{
										for (int32 StationId : Stations)
										{
											ReleaseInput->SetInputValue(MakePlayerChannel(StationId), 0.0f);
										}
									}
								}),
								ChargeLockSeconds,
								false);
						}),
						0.15f,
						false);
				}),
				TapCutSeconds,
				false);
		}
	};

	static TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs& Args)
	{
		return SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				SNew(SPitButtonSimulatorWidget)
			];
	}
}

void RegisterPitButtonSimulatorTab()
{
	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
		PitButtonSimulator::TabId,
		FOnSpawnTab::CreateStatic(&PitButtonSimulator::SpawnTab))
		.SetDisplayName(FText::FromString(TEXT("Pit Button Tester")))
		.SetTooltipText(FText::FromString(TEXT("Simulate 24-button pit station presses and modal presets during PIE/Simulate.")))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory())
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Modes"));
}

void UnregisterPitButtonSimulatorTab()
{
	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(PitButtonSimulator::TabId);
}

#endif // WITH_EDITOR
