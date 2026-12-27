#include "TowerProps.h"
#include "TowerRun.h"

#include "ProjectSande.h"
#include "TowerEncounter.h"
#include "TowerPieces.h"
#include "TowerPlayerController.h"
#include "TowerSightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "WorldScanComponent.h"

namespace TowerOffice
{
	using Kind = ETowerFixture;

	static FVector2D HalfSize(FVector Direction, double Along, double Across)
	{
		return FMath::Abs(Direction.X) > .5 ? FVector2D(Along, Across) : FVector2D(Across, Along);
	}

	static FVector Pivot(const FTowerLiveFixture& Live)
	{
		const FTowerFixture& Def = *Live.Def;
		const FBox Box = Live.Original->GetComponentsBoundingBox();
		// Rotate about the foremost lower edge, keeping the floor contact fixed.
		const double Front = FVector::DotProduct(Box.GetCenter() - Def.Origin, Def.Direction)
			+ FVector::DotProduct(Box.GetExtent(), Def.Direction.GetAbs());
		return Def.Origin + Def.Direction * Front;
	}

	static bool HasBody(UWorld* World, FVector Center, FVector2D Extent, AActor* Ignore = nullptr)
	{
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(TowerFixtureBody), false, Ignore);
		return World->OverlapBlockingTestByChannel(Center + FVector(0,0,54), FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeBox(FVector(Extent, 51.)), Query);
	}
}

void UTowerRun::SetupFixtures()
{
	if (!Enabled || !PC || !Fixtures.IsEmpty()) return;
	TSet<TWeakObjectPtr<AActor>> Bound;
	for (const FTowerFixture& Def : GetFloor().Fixtures)
	{
		FTowerLiveFixture Live;
		Live.Def = &Def;
		if (Def.Kind == ETowerFixture::Copier)
		{
			const FVector2D Extent = TowerOffice::HalfSize(Def.Direction, 30., 40.);
			const FVector2D Front = TowerOffice::HalfSize(Def.Direction, 49., 40.);
			if (!TowerOffice::HasBody(GetWorld(), Def.Origin, Extent) &&
				!TowerOffice::HasBody(GetWorld(), Def.Origin + Def.Direction * 80., Front))
			{
				Live.Original = SpawnCopier(Live);
				Live.Obstacle = FBox2D(FVector2D(Def.Origin)-Extent, FVector2D(Def.Origin)+Extent);
			}
		}
		else
		{
			int32 Matches = 0;
			for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
			{
				if (FVector::DistSquared(It->GetActorLocation(), Def.Origin) > 25.) continue;
				const UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh();
				if (!Mesh || Mesh->GetFName() != Def.Mesh) continue;
				Live.Original = *It;
				++Matches;
			}
			if (Matches != 1) Live.Original.Reset();
		}
		if (!Live.Original.IsValid() || Bound.Contains(Live.Original))
		{
			UE_LOG(LogProjectSande, Warning, TEXT("Fixture %s skipped: ambiguous, missing or obstructed at %s"),
				*Def.Id.ToString(), *Def.Origin.ToString());
			continue;
		}
		Bound.Add(Live.Original);
		if (Live.Obstacle.bIsValid) ++FurnitureRevision;
		Live.Spot = Put(ETowerSpot::Fixture, Def.Origin, NAME_None);
		Spots[Live.Spot].Range = 160.f;
		Spots[Live.Spot].Height = 100.f;
		Spots[Live.Spot].SoundOffset = Def.Approach - Def.Origin;
		Fixtures.Add(Live);
	}
}

const FTowerLiveFixture* UTowerRun::FixtureFor(int32 Id) const
{
	return Fixtures.FindByPredicate([Id](const FTowerLiveFixture& Live) { return Live.Spot == Id; });
}

FVector UTowerRun::FixtureApproach(int32 Id) const
{
	const auto* Live = FixtureFor(Id);
	return Live ? Live->Def->Approach : FVector::ZeroVector;
}

FString UTowerRun::FixtureText(int32 Id) const
{
	const auto* Live = FixtureFor(Id);
	if (!Live) return {};
	if (Live->Def->Kind == ETowerFixture::Cabinet) return TEXT("철제 캐비닛 넘어뜨리기");
	if (Live->Def->Kind == ETowerFixture::Cooler) return TEXT("정수기 넘어뜨리기");
	return Id == CopierSpot ? TEXT("복사기 작동 중") : TEXT("복사기 켜기");
}

int32 UTowerRun::FixtureCost(int32 Id) const
{
	const auto* Live = FixtureFor(Id);
	return Live && Live->Def->Kind == ETowerFixture::Copier ? 2 : 3;
}

FTowerPropPreview UTowerRun::PreviewFixture(int32 Id) const
{
	FTowerPropPreview Out;
	const FTowerLiveFixture* Live = FixtureFor(Id);
	if (!Enabled || !Live || !Live->Original.IsValid() || !SpotVisible(Id))
	{
		Out.Reason = TEXT("지금은 조작할 수 없습니다.");
		return Out;
	}
	const auto& Def = *Live->Def;
	Out.Cost = ActionCost(Id);
	Out.bConfirm = Def.Kind != ETowerFixture::Copier;
	if (Def.Kind == ETowerFixture::Copier)
	{
		Out.End = Def.Approach;
		Out.Noise = TowerTactics::AlarmReach;
		Out.Effect = TEXT("복사음 12초");
		if (Id == CopierSpot) Out.Reason = TEXT("복사기가 이미 작동 중입니다.");
	}
	else if (Def.Kind == ETowerFixture::Cabinet)
	{
		Out.End = TowerOffice::Pivot(*Live) + Def.Direction * 55.;
		Out.Extent = TowerOffice::HalfSize(Def.Direction, 55., 27.5);
		Out.Noise = 1400.f;
		Out.Effect = TEXT("전도 후 통행 차단");
		const FBox2D Area(FVector2D(Out.End)-Out.Extent, FVector2D(Out.End)+Out.Extent);
		if (Area.ExpandBy(45.).IsInsideOrOn(FVector2D(PC->GetNavAgentLocation())) &&
			FVector::Dist2D(Def.Origin, PC->GetNavAgentLocation()) <= Spots[Id].Range)
			Out.Reason = TEXT("캐비닛이 쓰러질 자리에서 비켜서세요.");
		// Only include visible occupants. The full clearance check, including the
		// flood for route preservation, is deferred until the final confirmation.
		for (int32 I = 0; I < Spots.Num(); ++I)
		{
			if (I != Id && Area.ExpandBy(55.).IsInsideOrOn(FVector2D(Spots[I].Ground)) && SpotVisible(I))
				Out.Reason = TEXT("캐비닛이 쓰러질 자리에 물건이 있습니다.");
		}
		const AActor* Listener = Foes()->Listener();
		if (Listener && !Listener->IsHidden() && PC->IsPointVisible(Listener->GetActorLocation()) &&
			Area.ExpandBy(45.).IsInsideOrOn(FVector2D(Listener->GetActorLocation())))
			Out.Reason = TEXT("안전하게 넘어뜨릴 공간이 부족합니다.");
		const AActor* Walker = Foes()->Walker();
		if (Walker && !Walker->IsHidden() && PC->IsPointVisible(Walker->GetActorLocation()))
		{
			const FVector2D Body(Walker->GetActorLocation());
			if (Area.IsInsideOrOn(Body))
			{
				Out.bVisibleHit = true;
				Out.Effect = TEXT("충돌 피해 15 · 넘어짐");
			}
			else if (Area.ExpandBy(TowerMotion::BodyRadius).IsInsideOrOn(Body))
				Out.Reason = TEXT("안전하게 넘어뜨릴 공간이 부족합니다.");
		}
	}
	else
	{
		Out.End = Def.Origin + Def.Direction * 160.;
		Out.Radius = float(TowerProps::SpillRadius);
		Out.Noise = 800.f;
		Out.Effect = TEXT("물웅덩이 · 발소리 2배");
	}
	if (Out.Reason.IsEmpty() && Out.Cost > AP) Out.Reason = TEXT("가구를 조작할 행동력이 부족합니다.");
	Out.bValid = Out.Reason.IsEmpty();
	return Out;
}

bool UTowerRun::BeginFixtureAim(int32 Id)
{
	if (bConfirmingFixture) return false;
	const auto Plan = PreviewFixture(Id);
	if (!Plan.bConfirm) return false;
	PC->CancelMove();
	FixtureAim = Id;
	bExpectedHit = Plan.bVisibleHit;
	Hover = Id;
	Notice(TEXT("전도 범위를 확인하세요. 좌클릭 확정 · 우클릭 취소"));
	return true;
}

void UTowerRun::UseFixture(int32 Id)
{
	const FTowerPropPreview Plan = PreviewFixture(Id);
	if (!Plan.bValid) { Notice(Plan.Reason); return; }
	if (!PointsFor(Plan.Cost) || FVector::Dist2D(PC->GetNavAgentLocation(), Spots[Id].Ground) > Spots[Id].Range) return;
	if (Plan.bConfirm)
	{
		if (Plan.bVisibleHit != bExpectedHit)
		{
			TGuardValue<bool> Recheck(bConfirmingFixture, false);
			BeginFixtureAim(Id);
			Notice(TEXT("전도 범위 안의 상황이 달라졌습니다. 다시 확인하세요."));
			return;
		}
		CommitTip(Id);
		return;
	}
	Pay(Plan.Cost);
	Noise(Plan.End, 12.f, ETowerItem::None, Id);
}

void UTowerRun::CommitTip(int32 Id)
{
	const FTowerLiveFixture* Live = FixtureFor(Id);
	if (!Live || !Live->Original.IsValid() || PropsBusy() || !SpotVisible(Id)) return;
	const auto& Def = *Live->Def;
	auto* Source = Cast<AStaticMeshActor>(Live->Original.Get());
	if (!Source || !Source->GetStaticMeshComponent()->GetStaticMesh()) return;
	FTowerTip Next;
	if (Def.Kind == ETowerFixture::Cabinet && !CabinetSafe(*Live, Next.Eject, Next.bHit))
	{
		Notice(TEXT("안전하게 넘어뜨릴 공간이 부족합니다."));
		return;
	}
	Next.Pivot = TowerOffice::Pivot(*Live);
	Next.Start = Source->GetActorTransform();
	auto* Copy = GetWorld()->SpawnActor<AStaticMeshActor>();
	if (!Copy) { Notice(TEXT("가구를 움직일 수 없습니다.")); return; }
	auto* Mesh = Copy->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (!Mesh->SetStaticMesh(Source->GetStaticMeshComponent()->GetStaticMesh()))
	{
		Copy->Destroy();
		return;
	}
	Copy->Tags.Add(TEXT("TowerFurniture"));
	Copy->Tags.Add(TEXT("ScanTarget"));
	Copy->SetActorTransform(Next.Start);
	if (Def.Kind == ETowerFixture::Cooler)
	{
		Next.Spill = SpawnSpill(Def.Origin + Def.Direction * 160.);
		if (!Next.Spill.IsValid()) { Copy->Destroy(); return; }
	}
	// All fallible setup has succeeded. The same actor survives the tip.
	PC->Pieces->DressTippingFixture(Copy, Def.Kind == ETowerFixture::Cabinet);
	Next.Spot = Id;
	Next.Falling = Copy;
	Tip = Next;
	Pay(ActionCost(Id));
	Spots[Id].bDone = true;
	PC->GetWorldScan()->RemoveScannedBox(Source->GetStaticMeshComponent()->Bounds.GetBox());
	Source->SetActorHiddenInGame(true);
	Source->GetStaticMeshComponent()->SetCanEverAffectNavigation(false);
	Source->SetActorEnableCollision(false);
	++FurnitureRevision;
}

void UTowerRun::AdvanceTip(float Delta)
{
	auto* Live = Fixtures.FindByPredicate([this](const FTowerLiveFixture& F) { return F.Spot == Tip.Spot; });
	auto* Copy = Cast<AStaticMeshActor>(Tip.Falling.Get());
	if (!Live || !Copy) { Tip = FTowerTip(); return; }
	const auto& Def = *Live->Def;
	Tip.Age += Delta;
	const double Alpha = FMath::Min(1., double(Tip.Age) / .46);
	const FQuat Tilt(FVector::CrossProduct(FVector::UpVector, Def.Direction), Alpha * Alpha * UE_DOUBLE_HALF_PI);
	Copy->SetActorLocationAndRotation(Tip.Pivot + Tilt.RotateVector(Tip.Start.GetLocation() - Tip.Pivot),
		Tilt * Tip.Start.GetRotation());
	if (Alpha < 1.) return;
	if (Def.Kind == ETowerFixture::Cabinet)
	{
		const FVector2D Center(Tip.Pivot + Def.Direction * 55.);
		const FVector2D Extent = TowerOffice::HalfSize(Def.Direction, 55., 27.5);
		// Play the impact before this very contact point becomes impassable.
		Foes()->InstantNoise(FVector(Center, 0.), 1400.f);
		if (Tip.bHit) Foes()->CabinetHit(Tip.Eject);
		Live->Obstacle = FBox2D(Center-Extent, Center+Extent);
		auto* Mesh = Copy->GetStaticMeshComponent();
		// Match the swept footprint to the existing cabinet's local width and height.
		const FVector Size = Mesh->GetStaticMesh()->GetBoundingBox().GetSize();
		if (Size.X > 0. && Size.Z > 0.)
			Copy->SetActorScale3D(FVector(55. / Size.X, Tip.Start.GetScale3D().Y, 110. / Size.Z));
		Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Mesh->SetCanEverAffectNavigation(true);
		Notice(TEXT("캐비닛이 바닥에 쓰러졌다."));
	}
	else
	{
		Live->Water = Def.Origin + Def.Direction * 160.;
		if (Tip.Spill.IsValid()) Tip.Spill->SetActorHiddenInGame(false);
		Foes()->InstantNoise(Live->Water.GetValue(), 800.f);
		Notice(TEXT("물이 바닥으로 쏟아졌다."));
	}
	Sound(7);
	++FurnitureRevision;
	Live->Original = Copy;
	Tip = FTowerTip();
}

bool UTowerRun::FurnitureBlocks(FVector From, FVector To, float Radius) const
{
	From.Z = To.Z = 0.;
	for (const FTowerLiveFixture& Live : Fixtures)
	{
		const FBox2D& Box = Live.Obstacle;
		if (!Box.bIsValid || !TowerProps::Intersects(From, To, Box.ExpandBy(Radius))) continue;
		// Recast routes a capsule around corners. A square padding would reject
		// the diagonal portion of an otherwise clear detour for both actors.
		if (Radius <= 0.f || TowerProps::Intersects(From, To, Box.ExpandBy(FVector2D(Radius,0.))) ||
			TowerProps::Intersects(From, To, Box.ExpandBy(FVector2D(0.,Radius)))) return true;
		for (double X : {Box.Min.X, Box.Max.X})
			for (double Y : {Box.Min.Y, Box.Max.Y})
				if (FMath::PointDistToSegmentSquared(FVector(X,Y,0.), From, To) <= FMath::Square(Radius)) return true;
	}
	return false;
}

bool UTowerRun::WetCell(FVector Center, FVector Point) const
{
	const auto& Sight = PC->GetSight();
	if (FVector::DistSquared2D(Center, Point) > FMath::Square(TowerProps::SpillRadius) + 1.e-6 || !Sight.CanTrace(Center, Point))
		return false;
	for (int32 I = 0; I < Sight.DoorCount(); ++I)
		if (TowerProps::Intersects(Center, Point, Sight.DoorPortal(I))) return false;
	return true;
}

bool UTowerRun::WaterEntry(FVector From, FVector To, float& OutDistance) const
{
	bool bFound = false;
	const FVector Ray = (To - From).GetSafeNormal2D();
	double Earliest = FVector::Dist2D(From, To);
	for (const auto& Live : Fixtures)
	{
		if (!Live.Water.IsSet()) continue;
		const FVector Center = Live.Water.GetValue();
		const double Along = FVector::DotProduct(Center - From, Ray);
		const double Disc = Along*Along + FMath::Square(TowerProps::SpillRadius) - FVector::DistSquared2D(Center, From);
		if (Disc < 0.) continue;
		const double Half = FMath::Sqrt(Disc);
		const double Begin = FMath::Max(0., Along-Half);
		const double End = FMath::Min(Earliest, Along+Half);
		// Exact circle entry, then check occlusion by a wall or doorway.
		if (End < Begin) continue;
		for (double D = Begin; ; D = FMath::Min(D+2., End))
		{
			if (WetCell(Center, From + Ray * D))
			{
				Earliest = D;
				bFound = true;
				break;
			}
			if (D >= End) break;
		}
	}
	if (bFound) OutDistance = float(Earliest);
	return bFound;
}
