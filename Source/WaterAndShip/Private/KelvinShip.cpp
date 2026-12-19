#include "KelvinShip.h"

#include "SWShipWakeEmitterComponent.h"
#include "ShipBoardingPoint.h"
#include "PlayerRespawnPointComponent.h"
#include "Room/SWRoomSnapshotComponent.h"

AKelvinShip::AKelvinShip()
{
	if (USWRoomSnapshotComponent* Snapshot = Cast<USWRoomSnapshotComponent>(GetDefaultSubobjectByName(TEXT("RoomSnapshot"))))
	{
		Snapshot->PersistenceClass = ESWRoomPersistenceClass::ManualAndReturn;
		Snapshot->bRequired = true;
	}
	ShipWakeEmitter = CreateDefaultSubobject<USWShipWakeEmitterComponent>(TEXT("ShipWakeEmitter"));
	Player0RespawnPoint = CreateDefaultSubobject<UPlayerRespawnPointComponent>(TEXT("Player0RespawnPoint"));
	Player0RespawnPoint->SetupAttachment(GetRootComponent());
	Player0RespawnPoint->SetRelativeLocation(FVector(0.0, -120.0, 420.0));
	Player0RespawnPoint->PlayerSlot = ESWPlayerSlot::Player0;
	Player1RespawnPoint = CreateDefaultSubobject<UPlayerRespawnPointComponent>(TEXT("Player1RespawnPoint"));
	Player1RespawnPoint->SetupAttachment(GetRootComponent());
	Player1RespawnPoint->SetRelativeLocation(FVector(0.0, 120.0, 420.0));
	Player1RespawnPoint->PlayerSlot = ESWPlayerSlot::Player1;
}


#include "MultiGameMode.h"
void AKelvinShip::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	ConfigureLevelChildActorsForServerReplication();
}

void AKelvinShip::BeginPlay()
{
 Super::BeginPlay();
 SWShipBoarding::InstallWaterlineCollision(*this);
 if (HasAuthority() && !ActorHasTag(TEXT("Enemy")))
  if (AMultiGameMode* Mode = GetWorld()->GetAuthGameMode<AMultiGameMode>())
  {
   Mode->RegisterPlayerRespawnShip(this);
   if (bIsSinking) Mode->NotifyPlayerShipSinking(this);
  }
}
