#include "TowerControlsGameMode.h"
#include "TowerPlayerController.h"
#include "TowerHUD.h"
#include "GameFramework/Character.h"
#include "UObject/ConstructorHelpers.h"

ATowerControlsGameMode::ATowerControlsGameMode()
{
	// Keep the template's rig, animation blueprint and locomotion settings.
	static ConstructorHelpers::FClassFinder<ACharacter> CharacterBP(
		TEXT("/Game/TopDown/Blueprints/BP_TopDownCharacter"));
	DefaultPawnClass = CharacterBP.Class;
	PlayerControllerClass = ATowerPlayerController::StaticClass();
	HUDClass = ATowerHUD::StaticClass();
}
