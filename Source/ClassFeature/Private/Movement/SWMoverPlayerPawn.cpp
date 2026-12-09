#include "Movement/SWMoverPlayerPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Audio/SWFoleyAudioProfile.h"
#include "Components/SWFoleyComponent.h"
#include "DefaultMovementSet/CharacterMoverComponent.h"
#include "DefaultMovementSet/Settings/CommonLegacyMovementSettings.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputMappingContext.h"
#include "MoverDataModelTypes.h"
#include "Movement/SWMoverWalkingMode.h"
#include "UObject/ConstructorHelpers.h"

ASWMoverPlayerPawn::ASWMoverPlayerPawn()
{
	bReplicates = true;
	SetReplicatingMovement(false);
	bUseControllerRotationYaw = false;

	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(42.f, 96.f);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	SetRootComponent(Capsule);

	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("CharacterMesh0"));
	Mesh->SetupAttachment(Capsule);
	Mesh->SetRelativeLocation(FVector(0, 0, -96));
	Mesh->SetRelativeRotation(FRotator(0, -90, 0));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> PreviewMesh(TEXT("/Game/jiwon/Characters/ChManUE5/SKM_ChMan_UE5"));
	if (PreviewMesh.Succeeded())
	{
		Mesh->SetSkeletalMeshAsset(PreviewMesh.Object);
	}

	Mover = CreateDefaultSubobject<USWPlayerMoverComponent>(TEXT("CharacterMover"));
	FoleyComponent = CreateDefaultSubobject<USWFoleyComponent>(TEXT("Foley"));
	FoleyComponent->ProfileOverride = TSoftObjectPtr<USWFoleyAudioProfile>(FSoftObjectPath(
		TEXT("/Game/Audio/Foley/DA_Mannequin_Foley.DA_Mannequin_Foley")));

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(Capsule);
	SpringArm->TargetArmLength = 400.f;
	SpringArm->bUsePawnControlRotation = true;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);

	static ConstructorHelpers::FObjectFinder<UInputMappingContext> DefaultInput(TEXT("/Game/Input/IMC_Default"));
	static ConstructorHelpers::FObjectFinder<UInputMappingContext> MouseInput(TEXT("/Game/Input/IMC_MouseLook"));
	static ConstructorHelpers::FObjectFinder<UInputAction> MoveInput(TEXT("/Game/Input/Actions/IA_Move"));
	static ConstructorHelpers::FObjectFinder<UInputAction> LookInput(TEXT("/Game/Input/Actions/IA_Look"));
	static ConstructorHelpers::FObjectFinder<UInputAction> MouseLookInput(TEXT("/Game/Input/Actions/IA_MouseLook"));
	static ConstructorHelpers::FObjectFinder<UInputAction> JumpInput(TEXT("/Game/Input/Actions/IA_Jump"));
	InputContexts = { DefaultInput.Object, MouseInput.Object };
	MoveAction = MoveInput.Object;
	LookAction = LookInput.Object;
	MouseLookAction = MouseLookInput.Object;
	JumpAction = JumpInput.Object;
}

void ASWMoverPlayerPawn::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	Mover->InputProducer = this;
	Mover->SetUpdatedComponent(Capsule);
	Mover->SetPrimaryVisualComponent(Mesh);
	Mesh->AddTickPrerequisiteComponent(Mover);
	if (auto* SharedSettings = Mover->FindSharedSettings_Mutable<UCommonLegacyMovementSettings>())
	{
		SharedSettings->MaxSpeed = 700.f;
		SharedSettings->JumpUpwardsSpeed = SWPlayerLocomotion::JumpLaunchSpeed;
	}
}

void ASWMoverPlayerPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (auto* Enhanced = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (MoveAction)
		{
			Enhanced->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ThisClass::Move);
			Enhanced->BindAction(MoveAction, ETriggerEvent::Completed, this, &ThisClass::StopMove);
			Enhanced->BindAction(MoveAction, ETriggerEvent::Canceled, this, &ThisClass::StopMove);
		}
		for (const UInputAction* Action : { LookAction.Get(), MouseLookAction.Get() })
		{
			if (Action)
			{
				Enhanced->BindAction(Action, ETriggerEvent::Triggered, this, &ThisClass::Look);
			}
		}
		if (JumpAction)
		{
			Enhanced->BindAction(JumpAction, ETriggerEvent::Started, this, &ThisClass::StartJump);
			Enhanced->BindAction(JumpAction, ETriggerEvent::Completed, this, &ThisClass::StopJump);
			Enhanced->BindAction(JumpAction, ETriggerEvent::Canceled, this, &ThisClass::StopJump);
		}
	}
	PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Pressed, this, &ThisClass::StartSprint);
	PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Released, this, &ThisClass::StopSprint);
	PlayerInputComponent->BindKey(EKeys::CapsLock, IE_Pressed, this, &ThisClass::ToggleWalk);
}

void ASWMoverPlayerPawn::PawnClientRestart()
{
	Super::PawnClientRestart();
	FoleyComponent->PrepareLocalAudio();
	RemoveInputContexts();
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (auto* Subsystem = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr)
	{
		InputSubsystem = Subsystem;
		for (UInputMappingContext* Context : InputContexts)
		{
			if (Context && !Subsystem->HasMappingContext(Context))
			{
				Subsystem->AddMappingContext(Context, 0);
				AddedContexts.Add(Context);
			}
		}
	}
}

void ASWMoverPlayerPawn::UnPossessed()
{
	RemoveInputContexts();
	Super::UnPossessed();
}

void ASWMoverPlayerPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveInputContexts();
	Super::EndPlay(EndPlayReason);
}

void ASWMoverPlayerPawn::RemoveInputContexts()
{
	if (auto* Subsystem = InputSubsystem.Get())
	{
		for (const auto& Entry : AddedContexts)
		{
			if (const auto* Context = Entry.Get())
			{
				Subsystem->RemoveMappingContext(Context);
			}
		}
	}
	AddedContexts.Reset();
	InputSubsystem.Reset();
	MoveIntent = FVector2D::ZeroVector;
	Requests = FSWPlayerLocomotionInputs();
	bJumpPressed = false;
	bJumpJustPressed = false;
}

FVector ASWMoverPlayerPawn::GetVelocity() const
{
	return Mover ? Mover->GetVelocity() : FVector::ZeroVector;
}

void ASWMoverPlayerPawn::ProduceInput_Implementation(int32 SimTimeMs, FMoverInputCmdContext& InputCmd)
{
	const AController* DrivingController = GetController();
	const bool bHasControl = DrivingController && !DrivingController->IsMoveInputIgnored();
	SWPlayerLocomotion::WriteMoverInput(InputCmd,
		bHasControl ? DrivingController->GetControlRotation() : GetActorRotation(),
		bHasControl ? MoveIntent : FVector2D::ZeroVector, bHasControl ? Requests : FSWPlayerLocomotionInputs(),
		bHasControl && bJumpPressed, bHasControl && bJumpJustPressed);
	bJumpJustPressed = false;
}

ESWPlayerGait ASWMoverPlayerPawn::GetMovementGait() const
{
	const auto* PlayerMover = Cast<USWPlayerMoverComponent>(Mover);
	return PlayerMover ? PlayerMover->GetGroundGaitState().Gait : ESWPlayerGait::Run;
}

ESWPlayerGait ASWMoverPlayerPawn::GetLastGroundMovementGait() const
{
	const auto* PlayerMover = Cast<USWPlayerMoverComponent>(Mover);
	return PlayerMover ? PlayerMover->GetGroundGaitState().LastGroundMoveGait : ESWPlayerGait::Run;
}

void ASWMoverPlayerPawn::Move(const FInputActionValue& Value)
{
	SetMoveIntent(Value.Get<FVector2D>());
}

void ASWMoverPlayerPawn::SetMoveIntent(FVector2D RightAndForward)
{
	MoveIntent = RightAndForward.ContainsNaN() ? FVector2D::ZeroVector : RightAndForward.GetClampedToMaxSize(1.0);
}

void ASWMoverPlayerPawn::Look(const FInputActionValue& Value)
{
	const FVector2D Axes = Value.Get<FVector2D>();
	AddControllerYawInput(Axes.X);
	AddControllerPitchInput(Axes.Y);
}

void ASWMoverPlayerPawn::StopMove() { MoveIntent = FVector2D::ZeroVector; }
void ASWMoverPlayerPawn::StartSprint() { SetSprintRequested(true); }
void ASWMoverPlayerPawn::StopSprint() { SetSprintRequested(false); }
void ASWMoverPlayerPawn::ToggleWalk() { SetWalkRequested(!Requests.bWantsWalk); }
void ASWMoverPlayerPawn::StartJump() { bJumpJustPressed = !bJumpPressed; bJumpPressed = true; }
void ASWMoverPlayerPawn::StopJump() { bJumpPressed = false; }
