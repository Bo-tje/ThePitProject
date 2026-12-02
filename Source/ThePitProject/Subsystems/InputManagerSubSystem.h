#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OSCServer.h"
#include "OSCClient.h"
#include "InputManagerSubSystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnInputChanged, FName, Channel, float, Value, float, Delta);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnChannelEvent, FName, Channel);

USTRUCT(BlueprintType)
struct FPitSyncConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OSC|Sync")
	int32 ChargeTimeMs = 2000;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OSC|Sync")
	int32 TapCutMaxMs = 400;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OSC|Sync")
	int32 IdleToAttractMs = 4000;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OSC|Sync")
	int32 MaxActivePerStation = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OSC|Sync")
	float MasterBPM = 120.0f;
};

UCLASS()
class THEPITPROJECT_API UInputManagerSubSystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UPROPERTY(BlueprintAssignable, Category = "Input")
	FOnInputChanged OnInputChanged;

	UPROPERTY(BlueprintAssignable, Category = "Input")
	FOnChannelEvent OnButtonPressed;

	UPROPERTY(BlueprintAssignable, Category = "Input")
	FOnChannelEvent OnButtonReleased;

	UFUNCTION(BlueprintCallable, Category = "Input")
	void SetInputValue(FName Channel, float NewValue);

	UFUNCTION(BlueprintPure, Category = "Input")
	float GetInputValue(FName Channel) const;

	UFUNCTION(BlueprintPure, Category = "Input")
	bool IsInputActive(FName Channel) const;

	// Server management (Incoming OSC)
	UFUNCTION(BlueprintCallable, Category = "OSC|Server")
	bool StartOSCServer(const FString& InIPAddress = TEXT("0.0.0.0"), int32 InPort = 8000);

	UFUNCTION(BlueprintCallable, Category = "OSC|Server")
	void StopOSCServer();

	// Client management (Outgoing OSC)
	UFUNCTION(BlueprintCallable, Category = "OSC|Client")
	bool StartOSCClient(const FString& InIPAddress = TEXT("127.0.0.1"), int32 InPort = 8888);

	UFUNCTION(BlueprintCallable, Category = "OSC|Client")
	void StopOSCClient();

	UFUNCTION(BlueprintCallable, Category = "OSC|Client")
	void SetClientEndpoint(const FString& InIPAddress, int32 InPort);

	// Generic OSC Senders
	UFUNCTION(BlueprintCallable, Category = "OSC|Sender")
	void SendOSCFloat(const FString& Address, float Value);

	UFUNCTION(BlueprintCallable, Category = "OSC|Sender")
	void SendOSCInt(const FString& Address, int32 Value);

	UFUNCTION(BlueprintCallable, Category = "OSC|Sender")
	void SendOSCBool(const FString& Address, bool Value);

	UFUNCTION(BlueprintCallable, Category = "OSC|Sender")
	void SendOSCString(const FString& Address, const FString& Value);

	// Dedicated ACK sender for reliable hardware controller handshake
	UFUNCTION(BlueprintCallable, Category = "OSC|Sender")
	void SendACK(const FString& InIPAddress, int32 SequenceId, int32 InPort = 8888);

	// Requests all hardware controllers to broadcast their current state snapshot and applies sync config
	UFUNCTION(BlueprintCallable, Category = "OSC|Sender")
	void RequestSync();

	UFUNCTION(BlueprintCallable, Category = "OSC|Sender")
	void SetSyncConfigAndSync(const FPitSyncConfig& NewConfig);

	// Dedicated LED & Hardware Output functions
	UFUNCTION(BlueprintCallable, Category = "OSC|Lighting")
	void SendLEDState(FName Channel, float Value);

	UFUNCTION(BlueprintCallable, Category = "OSC|Lighting")
	void SendAttractState(bool bEnableAttract);

	UFUNCTION(BlueprintCallable, Category = "OSC|Lighting")
	void SendAllLEDs(float Value);

private:
	UPROPERTY()
	TMap<FName, float> InputStateCache;

	UPROPERTY()
	TObjectPtr<UOSCServer> OSCServer;

	UPROPERTY()
	TObjectPtr<UOSCClient> OSCClient;

	UPROPERTY(EditAnywhere, Category = "OSC|Client")
	FString TargetClientIP = TEXT("192.168.0.101");

	UPROPERTY(EditAnywhere, Category = "OSC|Client")
	int32 TargetClientPort = 8888;

	UPROPERTY(EditAnywhere, Category = "OSC|Sync")
	FPitSyncConfig SyncConfig;

	// Maps UnitId -> last known IP so /pit/sync reaches every active ESP32 on the network
	TMap<int32, FString> UnitIPMap;

	// >0 when the entire installation is in room-wide attract mode (highest connected UNIT_ID)
	int32 GlobalAttractUnits = 0;

	double StartTimeSeconds = 0.0;
	FTSTicker::FDelegateHandle PeriodicSyncTickerHandle;

	int32 GetMaxConnectedUnitId() const;
	void SendSyncToIP(const FString& InIPAddress);
	void OnNativeOSCMessageReceived(const FOSCMessage& Message, const FString& IPAddress, uint16 Port);
	static FOSCAddress FormatOSCAddress(const FString& InAddress);
};
