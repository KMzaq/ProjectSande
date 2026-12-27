#include "TowerRun.h"
#include "TowerPlayerController.h"
#include "TowerPieces.h"
#include "CombatArt/TowerCopierFeed.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "UObject/UObjectGlobals.h"

namespace TowerOfficeArt
{
	// Indices into the existing UTowerPieces palette of unit meshes.
	enum EShape { Box = 0, Bevel = 1, Drum = 3 };

	template<class TRoot = USceneComponent>
	static AActor* NewFixture(UWorld* World, FVector Location, FRotator Rotation)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		if (!Actor) return nullptr;
		auto* Root = NewObject<TRoot>(Actor);
		Root->SetMobility(EComponentMobility::Movable);
		Actor->SetRootComponent(Root);
		Root->SetWorldLocationAndRotation(Location, Rotation);
		Root->RegisterComponent();
		return Actor;
	}

	struct FAssembly
	{
		AActor* Actor;
		const TArray<TObjectPtr<UStaticMesh>>& Shapes;
		const TMap<FName, TObjectPtr<UMaterialInterface>>& Paint;

		UStaticMeshComponent* Part(FName Color, FVector Center, FVector Size, EShape Shape = Box,
			FRotator Angle = FRotator::ZeroRotator, bool bSolid = false) const
		{
			return Surface(Paint.FindChecked(Color), Center, Size, Shape, Angle, bSolid);
		}

		UStaticMeshComponent* Surface(UMaterialInterface* Material, FVector Center, FVector Size, EShape Shape,
			FRotator Angle = FRotator::ZeroRotator, bool bSolid = false) const
		{
			UStaticMesh* Source = Shapes[Shape] ? Shapes[Shape].Get() : Shapes[Box].Get();
			const auto Bounds = Source->GetBounds();
			const FVector Scale = Size / (Bounds.BoxExtent * 2.);
			auto* Mesh = NewObject<UStaticMeshComponent>(Actor);
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetupAttachment(Actor->GetRootComponent());
			// The tipping actor's root is the original mesh. Its bounds alone
			// govern culling, even while the cabinet is rescaled on impact.
			Mesh->bUseAttachParentBound = Actor->GetRootComponent()->IsA<UStaticMeshComponent>();
			Mesh->SetStaticMesh(Source);
			Mesh->SetMaterial(0, Material);
			Mesh->SetRelativeTransform(FTransform(Angle, Center - Angle.RotateVector(Bounds.Origin * Scale), Scale));
			Mesh->SetCastShadow(bSolid);
			Mesh->SetGenerateOverlapEvents(false);
			Mesh->SetCanEverAffectNavigation(bSolid);
			Mesh->SetCollisionProfileName(bSolid ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
			// The tipping copy is tagged ScanTarget at the actor level. Even
			// non-colliding parts need an explicit exclusion from its scan.
			Mesh->ComponentTags.Add(bSolid ? TEXT("ScanTarget") : TEXT("NoScan"));
			Mesh->RegisterComponent();
			return Mesh;
		}
	};

	static UTowerCopierFeed* Display(const FTowerLiveFixture& Live)
	{
		return Live.Paper.IsValid() ? Cast<UTowerCopierFeed>(Live.Paper->GetAttachParent()) : nullptr;
	}
}

UTowerCopierFeed::UTowerCopierFeed()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SetCanEverAffectNavigation(false);
}

void UTowerCopierFeed::BindDisplay(ATowerPlayerController* Controller, UStaticMeshComponent* Sheet, UStaticMeshComponent* Lamp)
{
	Viewer = Controller;
	Paper = Sheet;
	Light = Lamp;
	SetFeeding(false, 0.f);
	SetComponentTickEnabled(FApp::CanEverRender());
}

void UTowerCopierFeed::SetFeeding(bool bOn, float SecondsRemaining)
{
	AtPulse = SecondsRemaining;
	if (Paper.IsValid()) Paper->SetVisibility(bOn);
	PresentFeed();
}

void UTowerCopierFeed::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	PresentFeed();
}

void UTowerCopierFeed::PresentFeed()
{
	if (!Paper.IsValid() || !Light.IsValid() || !FApp::CanEverRender()) return;
	const ATowerPlayerController* PC = Viewer.Get();
	const UTowerRun* Run = PC ? PC->GetRun() : nullptr;
	const bool bInSight = Run && PC->IsPointVisible(GetComponentLocation());
	Paper->SetHiddenInGame(!bInSight);
	Light->SetHiddenInGame(!bInSight);
	if (!bInSight) return;

	// A sheet advances in two roller strokes, then rests on the tray.
	// AlarmTime freezes in pause and on the player's combat turn.
	const bool bOn = Paper->GetVisibleFlag();
	const float Age = AtPulse - Run->AlarmTime;
	const double Feed = .36 * FMath::SmoothStep(.0f, .13f, Age) + .64 * FMath::SmoothStep(.16f, .46f, Age);
	const double Width = bOn ? 8. + 5. * Feed : 4.;
	Paper->SetRelativeLocation(FVector(bOn ? 34. + 10. * Feed : 43., -12., 78.));
	Light->SetRelativeScale3D(FVector(.09, Width / 100., .02));
	Light->SetRelativeLocation(FVector(24., 20.5 + Width * .5, 104.));
}

AActor* UTowerRun::SpawnCopier(FTowerLiveFixture& Live)
{
	const FTowerFixture& Def = *Live.Def;
	using namespace TowerOfficeArt;
	FAssembly M{NewFixture<UTowerCopierFeed>(GetWorld(), Def.Origin, Def.Direction.Rotation()), PC->Pieces->Shapes, PC->Pieces->Palette};
	if (!M.Actor) return nullptr;
	M.Actor->Tags.Add(TEXT("TowerFurniture"));
	M.Part("Steel", {0,0,45}, {60,80,90}, Box, FRotator::ZeroRotator, true);

	// The local +X side faces the interaction point. Dark reveals separate
	// two paper cassettes from the service hatch and the delivery rollers.
	M.Part("Black", {0,0,5}, {62,81,9});
	M.Part("Metal", {30,0,42}, {2,77,65});
	for (double Z : {20., 41.})
	{
		M.Part("Paper", {31,0,Z}, {3,74,19.5}, Bevel);
		M.Part("Black", {32.6,0,Z+4}, {1,27,5}, Bevel);
		M.Part("Steel", {33.5,0,Z+5.5}, {2,25,2});
		M.Part("176166", {32.7,28,Z}, {.6,8,6});
	}
	M.Part("Dado", {31,0,63}, {3,74,21}, Bevel);
	M.Part("Black", {32.9,23,64}, {2,19,12});
	for (double Z : {60.,64.,68.}) M.Part("Metal", {34,23,Z}, {1,17,1.4});
	M.Part("Paper", {32.7,-23,64}, {1,15,7});
	M.Part("a3512c", {33.4,-23,65}, {.5,13,2});
	M.Part("Black", {31,-12,81}, {4,43,12});
	M.Part("Metal", {40,-12,76}, {19,43,2});
	for (double S : {-1.,1.})
	{
		M.Part("176166", {40,-12+20*S,78}, {19,2,4}, Bevel);
		M.Part("Steel", {33,-12+10*S,82}, {6,6,10}, Drum, {0,0,90});
		M.Part("Black", {33,-12+10*S,82}, {6.6,6.6,5}, Drum, {0,0,90});
		M.Part("Metal", {-27,27*S,96}, {7,12,11}, Bevel);
	}

	// A dark platen seam, sloping feed rack and a pale stack are readable
	// from the orbit camera even when the front faces away.
	M.Part("Black", {0,0,91}, {61,81,4});
	M.Part("Paper", {-2,0,96}, {58,79,8}, Bevel);
	M.Part("176166", {-6,-7,101}, {40,53,2}, Bevel);
	M.Part("Black", {-17,-7,102.5}, {12,50,4}, Bevel);
	M.Part("e1ebeb", {1,-7,102}, {26,35,1.6}, Box, {6,0,0});
	for (double Y : {-26.,12.}) M.Part("Metal", {0,Y,103}, {25,2,4});
	M.Part("Black", {24,27,101}, {13,20,5}, Bevel);
	for (double Y : {22.,27.,32.}) M.Part("Metal", {13,Y,101}, {4,3,2});
	Live.Light = M.Part("Amber", {24,27,104}, {9,13,2});
	Live.Paper = M.Part("Paper", {43,-12,78}, {26,31,1});
	if (auto* Feed = TowerOfficeArt::Display(Live))
		Feed->BindDisplay(PC.Get(), Live.Paper.Get(), Live.Light.Get());
	return M.Actor;
}

void UTowerRun::CopierEffect(int32 Id, bool bOn)
{
	if (Id == INDEX_NONE) return;
	const FTowerLiveFixture* Live = FixtureFor(Id);
	if (!Live) return;
	if (Live->Light.IsValid()) Live->Light->SetMaterial(0, PC->Pieces->Palette.FindChecked(bOn ? TEXT("Mint") : TEXT("Amber")));
	if (auto* Feed = TowerOfficeArt::Display(*Live)) Feed->SetFeeding(bOn, AlarmTime);
}

void UTowerRun::CopierPulse()
{
	// A feed click over a soft roller thud, using existing project cues.
	Sound(4, .34f);
	Sound(6, .56f);
	NextChime = Time + 1.2f;
	const FTowerLiveFixture* Live = FixtureFor(CopierSpot);
	if (!Live) return;
	if (auto* Feed = TowerOfficeArt::Display(*Live)) Feed->SetFeeding(true, AlarmTime);
}

void UTowerPieces::DressTippingFixture(AActor* Falling, bool bCabinet)
{
	if (!FApp::CanEverRender() || !IsValid(Falling)) return;
	const auto* Root = Cast<UStaticMeshComponent>(Falling->GetRootComponent());
	if (!Root || !Root->GetStaticMesh()) return;
	using namespace TowerOfficeArt;
	FAssembly M{Falling, Shapes, Palette};
	// Both BR meshes fall onto the local -Y face. The +Y back becomes
	// the top surface, and all trim sits inside the existing raised rim.
	if (bCabinet)
	{
		// Lower stiffening ribs, dark pressed-metal inspection panel,
		// stamped louvers and a half-peeled inventory slip. Rear lip Y=33.5.
		for (double X : {-17.,17.}) M.Part("Metal", {X,33.11,33}, {3,.22,49});
		M.Part("Metal", {0,33.08,81}, {38,.16,34});
		for (double Z : {72.,78.,84.,90.})
			M.Part("Black", {0,33.24,Z}, {29,.16,2.8});
		M.Part("Paper", {-2,33.12,43}, {22,.2,17}, Box, {9,0,0});
		M.Part("a3512c", {-2.7,33.29,48}, {19,.14,3}, Box, {9,0,0});
		M.Part("Black", {-3,33.29,42}, {14,.14,1.5}, Box, {9,0,0});
		M.Part("Brass", {8,33.34,38}, {10,.15,4}, Box, {-29,0,0});
	}
	else
	{
		// The condenser is recessed under the shoulder (rear lip Y=17.75).
		M.Part("Metal", {0,17.55,35}, {29,.1,39});
		for (double Z : {21.,27.,33.,39.,45.,51.})
			M.Part("Black", {0,17.66,Z}, {24,.12,3.2});
		M.Part("176166", {0,17.42,71}, {26,.24,14});
		M.Part("Paper", {-3,17.61,71}, {15,.13,7});
		M.Part("Black", {-3,17.71,71}, {9,.06,2});
		// Shrink band around the existing bottle, between its two rib pairs.
		M.Part("176166", {0,1,117}, {27.5,27.5,9}, Drum);
		M.Part("e1ebeb", {0,1,119}, {27.8,27.8,2}, Drum);
	}
}

AActor* UTowerRun::SpawnSpill(FVector Center)
{
	using namespace TowerOfficeArt;
	FAssembly M{NewFixture(GetWorld(), Center, FRotator::ZeroRotator), PC->Pieces->Shapes, PC->Pieces->Palette};
	if (!M.Actor) return nullptr;
	M.Actor->SetActorHiddenInGame(true);
	M.Actor->Tags.Add(TEXT("NoScan"));
	M.Actor->SetActorEnableCollision(false);
	if (!FApp::CanEverRender()) return M.Actor;

	// Reuse the floor's fibres and the jug's smooth finish if they're resident.
	// Both are local instances: the dry floor and the remaining cooler stay dry.
	UMaterialInterface* Damp = M.Paint.FindChecked("Dado");
	UMaterialInterface* Water = M.Paint.FindChecked("176166");
	if (auto* Carpet = FindObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Tower/Environment/Backrooms/Materials/MI_BR_Carpet.MI_BR_Carpet")))
	{
		auto* Fabric = UMaterialInstanceDynamic::Create(Carpet, M.Actor);
		Fabric->SetVectorParameterValue("Tint", FLinearColor(.17f,.38f,.61f));
		Damp = Fabric;
	}
	if (auto* Bottle = FindObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Tower/Environment/Backrooms/Materials/MI_BR_Bottle.MI_BR_Bottle")))
	{
		auto* Film = UMaterialInstanceDynamic::Create(Bottle, M.Actor);
		Film->SetVectorParameterValue("Paint", FLinearColor(.025f,.13f,.145f));
		Film->SetScalarParameterValue("Rough", .18f);
		Water = Film;
	}

	// Cache the original four-corner test. Broad horizontal runs merge
	// vertically as well, to avoid thin texture strips across the central area.
	constexpr int32 R = int32(TowerProps::SpillRadius);
	constexpr int32 Step = 10;
	constexpr int32 N = 2 * R / Step;
	bool Wet[N+1][N+1];
	for (int32 Y = 0; Y <= N; ++Y)
		for (int32 X = 0; X <= N; ++X)
			Wet[Y][X] = WetCell(Center, Center + FVector(Step*X-R,Step*Y-R,0));
	TArray<FIntRect> Runs;
	Runs.Reserve(N);
	for (int32 Y = 0; Y < N; ++Y)
	{
		int32 First = INDEX_NONE;
		for (int32 X = 0; X <= N; ++X)
		{
			if (X < N && Wet[Y][X] && Wet[Y][X+1] && Wet[Y+1][X] && Wet[Y+1][X+1])
			{
				if (First == INDEX_NONE) First = X;
				continue;
			}
			if (First == INDEX_NONE) continue;
			auto* Above = Runs.FindByPredicate([=](const FIntRect& Run)
				{ return Run.Max.Y == Y && Run.Min.X == First && Run.Max.X == X; });
			if (Above) Above->Max.Y = Y+1;
			else Runs.Emplace(First, Y, X, Y+1);
			First = INDEX_NONE;
		}
	}
	for (const auto& Run : Runs)
	{
		const FVector Mid(.5*Step*(Run.Min.X+Run.Max.X)-R, .5*Step*(Run.Min.Y+Run.Max.Y)-R, .59);
		const FVector Size(Step*Run.Width(), Step*Run.Height(), .16);
		M.Surface(Damp, Mid, Size, Box);
	}

	// Pools, beads and broken fluorescent reflections sit strictly inside
	// the wet tiles. In particular nothing can cross the return by cooler B.
	auto Pool = [&](int32 Left, int32 Top, int32 Right, int32 Bottom, double H, bool bGlint)
	{
		if (Left < -R || Right > R || Top < -R || Bottom > R) return;
		for (int32 Y = (Top+R)/Step; Y <= (Bottom+R)/Step; ++Y)
			for (int32 X = (Left+R)/Step; X <= (Right+R)/Step; ++X)
				if (!Wet[Y][X]) return;
		const FVector Mid(.5*(Left+Right), .5*(Top+Bottom), H);
		const double W = Right-Left, D = Bottom-Top;
		M.Surface(Water, Mid, {W,D,.10}, Drum);
		if (!bGlint) return;
		const FVector Highlight(Mid.X-.12*W, Mid.Y+.22*D, .93);
		M.Part("Glass", Highlight, {.32*W,2.8,.12}, Drum);
		M.Part("e1ebeb", Highlight+FVector(.1*W,-4.,.02), {.19*W,1.5,.10}, Drum);
	};
	Pool(-80,-80, 70, 40, .70, true);
	Pool(-40,-20,100, 90, .76, true);
	Pool(-90, 10,-10, 70, .82, true);
	Pool( 60,-40,100,  0, .80, false);
	Pool(-40, 80,  0,100, .71, false);
	Pool( 50, 90, 70,100, .71, false);
	Pool(100,-30,120,-20, .71, false);
	Pool(-90, 80,-80, 90, .71, false);
	return M.Actor;
}
