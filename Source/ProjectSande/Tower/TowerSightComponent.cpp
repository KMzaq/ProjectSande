#include "TowerSightComponent.h"

#include "TowerFloor.h"
#include "WorldScanComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RHITypes.h"
#include "Sound/SoundWave.h"
#include "TextureResource.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr int32 Resolution = 768;
	constexpr double Reach = 214.;
	constexpr double EntryDepth = 120.; // cm past the room-facing side of the closed panel
	constexpr float SlideTime = .36f;

	FBox2D Footprint(const AActor* Actor)
	{
		const FBox Box = Actor->GetComponentsBoundingBox();
		return FBox2D(FVector2D(Box.Min), FVector2D(Box.Max));
	}

	FVector DoorNormal(const FBox2D& Portal, FVector From)
	{
		const FVector2D Center = Portal.GetCenter(), Size = Portal.GetSize();
		return Size.X > Size.Y ? FVector(0., From.Y < Center.Y ? -1. : 1., 0.)
			: FVector(From.X < Center.X ? -1. : 1., 0., 0.);
	}

	int32 FirstPixel(double Value)
	{
		return FMath::Clamp(FMath::CeilToInt(Value - .5), 0, Resolution);
	}

}

FVector2D UTowerSightComponent::Texel(FVector2D Point) const
{
	return Point / (MaskSpan / Resolution) + FVector2D(Resolution / 2.);
}

FIntRect UTowerSightComponent::InteriorPixels(const TowerSpace::FLink& Link) const
{
	const FBox2D Bounds = Link.Bounds().ExpandBy(14.);
	const FVector2D Min = Texel(Bounds.Min), Max = Texel(Bounds.Max);
	// Keep the original wall face on the plan even when mask scale changes.
	const FVector2D InnerEdge = Texel(FVector2D(Link.Threshold) + FVector2D(12., 0.));
	return FIntRect(FirstPixel(InnerEdge.X), FirstPixel(Min.Y), FirstPixel(Max.X), FirstPixel(Max.Y));
}

UTowerSightComponent::UTowerSightComponent()
{
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
		TEXT("/Game/Tower/Visibility/M_Visibility.M_Visibility"));
	Overlay = Material.Object;
	static ConstructorHelpers::FObjectFinder<USoundWave> SlideOpen(TEXT("/Game/Tower/Audio/SW_DoorOpen"));
	static ConstructorHelpers::FObjectFinder<USoundWave> SlideClosed(TEXT("/Game/Tower/Audio/SW_DoorClose"));
	static ConstructorHelpers::FObjectFinder<USoundWave> Tone(TEXT("/Game/Tower/Audio/SW_RoomTone"));
	OpenSound = SlideOpen.Object;
	CloseSound = SlideClosed.Object;
	RoomTone = Tone.Object;
}

bool UTowerSightComponent::HasFloor() const
{
	return Floor && Floor->bPlayable && MaskSpan > 0.;
}

const FTowerFloor& UTowerSightComponent::GetFloor() const
{
	check(Floor);
	return *Floor;
}

void UTowerSightComponent::InitializeFloor(UCameraComponent* Camera, FVector Location)
{
	Floor = &TowerFloors::Resolve(GetWorld());
	MaskSpan = Floor->Space.MaskHalfExtent * 2.;
	if (!HasFloor()) return;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("TowerWall")))
		{
			Walls.Add(Footprint(*It));
		}
		else if (It->ActorHasTag(TEXT("TowerDoor")))
		{
			FDoor& Door = Doors.AddDefaulted_GetRef();
			Door.Panel = *It;
			Door.Center = It->GetActorLocation();
			Door.Portal = Footprint(*It);
			const int32 Tag = It->Tags.IndexOfByKey(FName(TEXT("TowerDoor"))) + 1;
			Door.Id = It->Tags.IsValidIndex(Tag) ? It->Tags[Tag].ToString() : FString();
			Door.RoomIndex = Floor->Space.FindRoom(Door.Id);
		}
	}
	for (int32 Index = 0; Index < Floor->Space.Rooms.Num(); ++Index)
	{
		const FTowerRoom& Room = Floor->Space.Rooms[Index];
		if (!Room.PrepareLink) continue;
		const int32 DoorIndex = Doors.IndexOfByPredicate([&Room](const FDoor& Door) { return Door.Id == Room.Id; });
		if (DoorIndex == INDEX_NONE) continue;
		TowerSpace::FLink Link;
		Link.RoomId = Room.Id;
		Link.RoomIndex = Index;
		Link.DoorIndex = DoorIndex;
		if (Room.PrepareLink(GetWorld(), Doors[DoorIndex].Center, Link))
		{
			Links.Add(MoveTemp(Link));
		}
	}
	if (UAudioComponent* Tone = UGameplayStatics::CreateSound2D(this, RoomTone))
	{
		Tone->FadeIn(.8f);
	}

	// R = current visibility, G = explored, B = permanent wall plan.
	Pixels.SetNumZeroed(Resolution * Resolution);
	PaintWalls();

	Eye = FVector2D(Location);
	Rows.SetNum(Resolution);
	const int32 StartingRoom = CurrentRoomIndex();
	VisitedRooms.Reset();
	if (StartingRoom != INDEX_NONE) VisitedRooms.Add(StartingRoom);
	bFirstVisitPending = false;
	RebuildBlockers(StartingRoom);
	DrawField();
	if (!FApp::CanEverRender() || !Overlay) return;

	// Passing pixels to CreateTransient would allocate a GPU resource before
	// the mask's sampler and color space have been set, then allocate it again.
	Mask = UTexture2D::CreateTransient(Resolution, Resolution, PF_B8G8R8A8);
	if (!Mask) return;
	Mask->SRGB = false;
	Mask->NeverStream = true;
	Mask->AddressX = TA_Clamp;
	Mask->AddressY = TA_Clamp;
	Mask->Filter = TF_Bilinear;
	auto& Mip = Mask->GetPlatformData()->Mips[0].BulkData;
	FMemory::Memcpy(Mip.Lock(LOCK_READ_WRITE), Pixels.GetData(), Pixels.Num() * sizeof(FColor));
	Mip.Unlock();
	Mask->UpdateResource();
	auto* Material = UMaterialInstanceDynamic::Create(Overlay, this);
	Material->SetTextureParameterValue(TEXT("SightMask"), Mask);
	Material->SetScalarParameterValue(TEXT("InvWorldSize"), 1.f / float(MaskSpan));
	Camera->PostProcessBlendWeight = 1.f;
	Camera->AddOrUpdateBlendable(Material, 1.f);
}

void UTowerSightComponent::UpdateSight(FVector Location, float DeltaSeconds)
{
	if (!HasFloor()) return;
	Eye = FVector2D(Location);
	const bool bConnected = ConnectInteriors();
	bool bDoorsMoved = false;
	for (FDoor& Door : Doors)
	{
		AActor* Panel = Door.Panel.Get();
		const float Target = Door.bOpening ? 1.f : 0.f;
		if (!Panel || Door.Amount == Target) continue;
		if (!Door.bOpening && InThreshold(Door))
		{
			Door.bOpening = true;
			continue;
		}
		Door.Amount = FMath::FInterpConstantTo(Door.Amount, Target, DeltaSeconds, 1.f / SlideTime);
		const FVector2D Size = Door.Portal.GetSize();
		const FVector Slide = Size.X > Size.Y ? FVector(Size.X, 0, 0) : FVector(0, Size.Y, 0);
		Panel->SetActorLocation(Door.Center + Slide * FMath::SmoothStep(0.f, 1.f, Door.Amount));
		Panel->SetActorEnableCollision(Door.Amount < 1.f);
		Panel->SetActorHiddenInGame(Door.Amount == 1.f);
		bDoorsMoved = true;
	}
	// Even a sub-texel step over the threshold must update visibility immediately.
	const int32 Room = CurrentRoomIndex();
	const bool bRoomChanged = Room != ViewRoom;
	if (bRoomChanged)
	{
		// Only the pawn crossing a room boundary counts, never the camera, scan or door.
		bFirstVisitPending = Room != INDEX_NONE && !VisitedRooms.Contains(Room);
		if (bFirstVisitPending) VisitedRooms.Add(Room);
	}
	const bool bViewChanged = bConnected || bDoorsMoved || bRoomChanged;
	if (bViewChanged) RebuildBlockers(Room);
	FIntRect MemoryUpdate(Resolution, Resolution, 0, 0);
	for (TowerSpace::FLink& Link : Links)
	{
		const bool bInside = Link.bConnected && Room == Link.RoomIndex;
		if (bInside != Link.bShowMemory)
		{
			if (!bInside && InteriorScan.IsValid())
			{
				InteriorScan->CancelScan();
				InteriorScan.Reset();
			}
			Link.bShowMemory = bInside;
			MemoryUpdate.Union(InteriorPixels(Link));
		}
	}
	if (bViewChanged || !Eye.Equals(LastDrawn, 1.5) || MemoryUpdate.Width() > 0)
	{
		FIntRect Dirty = DrawField();
		if (MemoryUpdate.Width() > 0) Dirty.Union(MemoryUpdate);
		// The wall channel changes beyond the current sight polygon as well.
		if (bConnected) Dirty = FIntRect(0, 0, Resolution, Resolution);
		if (Mask && Dirty.Width() > 0 && Dirty.Height() > 0) Upload(Dirty);
	}
}

bool UTowerSightComponent::ConnectInteriors()
{
	bool bChanged = false;
	for (TowerSpace::FLink& Link : Links)
	{
		if (Link.bConnected) continue;
		// Manual open, scripted open and scenarios starting inside all use the
		// same connection. Camera movement never changes the floor layout.
		if (!Doors[Link.DoorIndex].bOpening && CurrentRoomIndex() != Link.RoomIndex) continue;
		if (!Link.Connect()) continue;
		Walls.RemoveSingle(Link.OriginalWall);
		TArray<AActor*> Children;
		Link.Interior->GetAttachedActors(Children);
		for (AActor* Part : Children)
		{
			if (Part->ActorHasTag(TEXT("TowerWall"))) Walls.Add(Footprint(Part));
		}
		bChanged = true;
	}
	if (bChanged) PaintWalls();
	return bChanged;
}

void UTowerSightComponent::PaintWalls()
{
	for (FColor& Pixel : Pixels) Pixel.B = 0;
	for (const FBox2D& Wall : Walls)
	{
		const FVector2D Min = Texel(Wall.Min);
		const FVector2D Max = Texel(Wall.Max);
		for (int32 Y = FirstPixel(Min.Y); Y < FirstPixel(Max.Y); ++Y)
		{
			for (int32 X = FirstPixel(Min.X); X < FirstPixel(Max.X); ++X)
			{
				Pixels[Y * Resolution + X].B = 255;
			}
		}
	}
}

void UTowerSightComponent::RebuildBlockers(int32 RoomIndex)
{
	ViewRoom = RoomIndex;
	Blockers.Reset(Walls.Num() + 2 * Doors.Num());
	Blockers.Append(Walls);
	for (const FDoor& Door : Doors)
	{
		if (Door.Amount < 1.f && Door.Panel.IsValid()) Blockers.Add(Footprint(Door.Panel.Get()));
	}
	PhysicalCount = Blockers.Num();
	for (const FDoor& Door : Doors)
	{
		if (Door.Amount <= 0.f || Door.RoomIndex == INDEX_NONE || VisitedRooms.Contains(Door.RoomIndex)) continue;

		// A ray may enter the strip but must stop where it leaves it, including
		// sideways. Keep it fixed to the doorway while the moving panel occludes it.
		const FVector2D RoomCenter = Floor->Space.Rooms[Door.RoomIndex].Bounds.GetCenter();
		const FVector2D End(DoorFace(Door.Portal, FVector(RoomCenter, 0.), EntryDepth));
		const FVector2D Center = Door.Portal.GetCenter();
		const FVector2D Size = Door.Portal.GetSize();
		const int32 Axis = Size.X > Size.Y ? 1 : 0;
		FBox2D Strip = Door.Portal;
		Strip.Min[Axis] = FMath::Min(Center[Axis], End[Axis]);
		Strip.Max[Axis] = FMath::Max(Center[Axis], End[Axis]);
		Blockers.Add(Strip);
	}
	++BlockerRevision;
}

// Slab intersections against the same footprints for clicks and rendering.
// Include the thickness of the visible wall in the image so its top remains legible.
double UTowerSightComponent::RayLength(FVector2D Origin, FVector2D Direction, ERay Mode, double StopBefore) const
{
	const double InvX = 1. / (Direction.X == 0. ? 1.e-12 : Direction.X);
	const double InvY = 1. / (Direction.Y == 0. ? 1.e-12 : Direction.Y);
	double Limit = MaskSpan * 1.5;
	const int32 Count = Mode == ERay::Physical ? PhysicalCount : Blockers.Num();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FBox2D& Box = Blockers[Index];
		const double X1 = (Box.Min.X - Origin.X) * InvX;
		const double X2 = (Box.Max.X - Origin.X) * InvX;
		const double Y1 = (Box.Min.Y - Origin.Y) * InvY;
		const double Y2 = (Box.Max.Y - Origin.Y) * InvY;
		const double Near = FMath::Max(FMath::Min(X1, X2), FMath::Min(Y1, Y2));
		const double Far = FMath::Min(FMath::Max(X1, X2), FMath::Max(Y1, Y2));
		if (Near <= Far && Far > 0.)
		{
			const double Hit = (Mode == ERay::Surface || Index >= PhysicalCount) ? Far : Near;
			// Point queries only need one blocker before their endpoint.
			if (Mode != ERay::Surface && Hit < StopBefore) return Hit;
			Limit = FMath::Min(Limit, Hit);
		}
	}
	return Limit;
}

bool UTowerSightComponent::CanSee(FVector Point) const
{
	return ClearSegment(Eye, FVector2D(Point), ERay::Sight);
}

bool UTowerSightComponent::CanTrace(FVector From, FVector To) const
{
	return ClearSegment(FVector2D(From), FVector2D(To), ERay::Physical);
}

bool UTowerSightComponent::ClearSegment(FVector2D From, FVector2D To, ERay Mode) const
{
	const FVector2D Delta = To - From;
	if (!HasFloor() || Delta.IsNearlyZero()) return true;
	const double Length = Delta.Size();
	return Length <= RayLength(From, Delta / Length, Mode, Length);
}

FVector UTowerSightComponent::ClipFloorRay(FVector From, FVector UnitDirection, float Distance) const
{
	// End tactical markings just inside the visible face of a wall or sliding door.
	const double Wall = RayLength(FVector2D(From), FVector2D(UnitDirection), ERay::Physical);
	return From + UnitDirection * FMath::Clamp(Wall - 2., 0., double(Distance));
}

bool UTowerSightComponent::OpenRoom(const FString& Id)
{
	if (Id.IsEmpty()) return false;
	for (FDoor& Door : Doors)
	{
		if (Door.Id == Id && !Door.bOpening && Door.Panel.IsValid())
		{
			Door.bOpening = true;
			SlideSound = UGameplayStatics::SpawnSound2D(this, OpenSound);
			return true;
		}
	}
	return false;
}

bool UTowerSightComponent::WasSeen(FVector Point) const
{
	if (!HasFloor()) return true;
	const FVector2D UV = Texel(FVector2D(Point));
	const int32 X = FMath::FloorToInt(UV.X), Y = FMath::FloorToInt(UV.Y);
	return X >= 0 && Y >= 0 && X < Resolution && Y < Resolution && Pixels[Y * Resolution + X].G != 0;
}

bool UTowerSightComponent::MaskHides(FVector Point) const
{
	// R includes the exposed surface of the first wall. A trace to its centre
	// would incorrectly classify that same wall as hidden by itself.
	const FVector2D UV = Texel(FVector2D(Point));
	const int32 X = FMath::FloorToInt(UV.X), Y = FMath::FloorToInt(UV.Y);
	return X >= 0 && Y >= 0 && X < Resolution && Y < Resolution && Pixels[Y * Resolution + X].R == 0;
}

FIntRect UTowerSightComponent::DrawField()
{
	LastDrawn = Eye;

	// A ray just past each side of every corner captures thin door slits at
	// long range. Sorting the intersections gives the full 360-degree polygon.
	Angles.Reset(8 * Blockers.Num() + 4);
	// A floor can have open edges or no walls at all. Include the mask corners
	// so the polygon still spans every unobstructed part of the floor.
	const double Half = MaskSpan * .5;
	for (double X : {-Half, Half})
		for (double Y : {-Half, Half})
			Angles.Add(FMath::Atan2(Y - Eye.Y, X - Eye.X));
	for (const FBox2D& Box : Blockers)
	{
		for (double X : {Box.Min.X, Box.Max.X})
		{
			for (double Y : {Box.Min.Y, Box.Max.Y})
			{
				const double Angle = FMath::Atan2(Y - Eye.Y, X - Eye.X);
				Angles.Add(Angle - .00001);
				Angles.Add(Angle + .00001);
			}
		}
	}
	Angles.Sort();

	// Scan-convert the polygon once per movement, retaining the explored plan.
	FVector2D First = FVector2D::ZeroVector, Previous = FVector2D::ZeroVector;
	for (int32 Index = 0; Index <= Angles.Num(); ++Index)
	{
		FVector2D End;
		if (Index == Angles.Num()) End = First;
		else
		{
			if (Index > 0 && Angles[Index] == Angles[Index - 1]) continue;
			FVector2D Direction;
			FMath::SinCos(&Direction.Y, &Direction.X, Angles[Index]);
			End = Texel(Eye + Direction * RayLength(Eye, Direction, ERay::Surface));
		}
		if (Index == 0) First = End;
		else
		{
			const int32 StartY = FirstPixel(FMath::Min(Previous.Y, End.Y));
			const int32 EndY = FirstPixel(FMath::Max(Previous.Y, End.Y));
			for (int32 Y = StartY; Y < EndY; ++Y)
			{
				const double Alpha = (Y + .5 - Previous.Y) / (End.Y - Previous.Y);
				Rows[Y].Current.Add(FirstPixel(FMath::Lerp(Previous.X, End.X, Alpha)));
			}
		}
		Previous = End;
	}
	// Sorted pairs describe half-open spans. Sweep the old and new edges
	// together and write only where their inside/outside parity differs.
	FIntRect Dirty(Resolution, Resolution, 0, 0);
	for (int32 Y = 0; Y < Resolution; ++Y)
	{
		auto& Row = Rows[Y];
		if (Row.Previous.IsEmpty() && Row.Current.IsEmpty()) continue;
		Row.Current.Sort();
		if (Row.Current.Num() & 1) Row.Current.Pop(EAllowShrinking::No);
		if (Row.Previous != Row.Current)
		{
			int32 Old = 0, Now = 0, X = 0;
			while (Old < Row.Previous.Num() || Now < Row.Current.Num())
			{
				const int32 A = Old < Row.Previous.Num() ? Row.Previous[Old] : Resolution + 1;
				const int32 B = Now < Row.Current.Num() ? Row.Current[Now] : Resolution + 1;
				const int32 End = FMath::Min(A, B);
				if (X < End && ((Old ^ Now) & 1))
				{
					Dirty.Union(FIntRect(X, Y, End, Y + 1));
					const uint8 Visible = (Now & 1) ? 255 : 0;
					for (int32 I = X; I < End; ++I)
					{
						FColor& Pixel = Pixels[Y * Resolution + I];
						Pixel.R = Visible;
						Pixel.G |= Visible;
					}
				}
				if (A == End) ++Old;
				if (B == End) ++Now;
				X = End;
			}
			Swap(Row.Previous, Row.Current);
		}
		Row.Current.Reset();
	}
	return Dirty;
}

void UTowerSightComponent::Upload(const FIntRect& Dirty)
{
	// Both the tightly packed pixels and their destination must outlive this
	// frame. The cleanup callback retains them until the RHI is finished.
	struct FSnapshot
	{
		FUpdateTextureRegion2D Region;
		TArray<uint8> Bytes;
	};
	const auto Snapshot = MakeShared<FSnapshot, ESPMode::ThreadSafe>();
	Snapshot->Region = FUpdateTextureRegion2D(Dirty.Min.X, Dirty.Min.Y, 0, 0, Dirty.Width(), Dirty.Height());
	const int32 Pitch = Dirty.Width() * sizeof(FColor);
	Snapshot->Bytes.SetNumUninitialized(Pitch * Dirty.Height());
	for (int32 Y = 0; Y < Dirty.Height(); ++Y)
	{
		const FColor* Source = &Pixels[(Dirty.Min.Y + Y) * Resolution + Dirty.Min.X];
		FMemory::Memcpy(Snapshot->Bytes.GetData() + Y * Pitch, Source, Pitch);
	}
	// Keep explored cells in CPU memory. Outside the host room only the
	// currently visible slice through its open door belongs on the screen.
	for (const TowerSpace::FLink& Link : Links)
	{
		if (!Link.bConnected || Link.bShowMemory) continue;
		FIntRect Region = InteriorPixels(Link);
		Region.Clip(Dirty);
		for (int32 Y = Region.Min.Y; Y < Region.Max.Y; ++Y)
		{
			auto* Row = reinterpret_cast<FColor*>(Snapshot->Bytes.GetData() + (Y - Dirty.Min.Y) * Pitch);
			for (int32 X = Region.Min.X; X < Region.Max.X; ++X) Row[X - Dirty.Min.X].G = 0;
		}
	}
	Mask->UpdateTextureRegions(0, 1, &Snapshot->Region, Pitch, sizeof(FColor), Snapshot->Bytes.GetData(),
		[Snapshot](uint8*, const FUpdateTextureRegion2D*) {});
}

bool UTowerSightComponent::InThreshold(const FDoor& Door) const
{
	const FBox2D Threshold = Door.Portal.ExpandBy(60.);
	return Threshold.IsInside(Eye) || (EnemyInPortal && EnemyInPortal(Threshold));
}

bool UTowerSightComponent::Reachable(const FDoor& Door) const
{
	return Door.Panel.IsValid() && CanSee(DoorFace(Door.Portal, FVector(Eye, 0.), 4.));
}

FVector UTowerSightComponent::DoorFace(const FBox2D& Portal, FVector From, double Clearance)
{
	const FVector2D Extent = Portal.GetExtent();
	return FVector(Portal.GetCenter(), 0.) + DoorNormal(Portal, From) * (FMath::Min(Extent.X, Extent.Y) + Clearance);
}

int32 UTowerSightComponent::NearestDoor() const
{
	int32 Result = INDEX_NONE;
	double Distance = Reach;
	for (int32 I = 0; I < Doors.Num(); ++I)
	{
		const FDoor& Door = Doors[I];
		const double Range = FVector2D::Distance(Eye, FVector2D(Door.Center));
		if (Range < Distance && Reachable(Door))
		{
			Distance = Range;
			Result = I;
		}
	}
	return Result;
}

int32 UTowerSightComponent::DoorForActor(const AActor* Actor) const
{
	return Doors.IndexOfByPredicate([this, Actor](const FDoor& Door) {
		return Door.Panel.Get() == Actor && Reachable(Door);
	});
}

FVector UTowerSightComponent::Approach(int32 Index) const
{
	const FBox2D& Portal = Doors[Index].Portal;
	return FVector(Portal.GetCenter(), 0.) + DoorNormal(Portal, FVector(Eye, 0.)) * 127.;
}

bool UTowerSightComponent::DoorMoving(int32 Index) const
{
	if (!Doors.IsValidIndex(Index)) return false;
	const FDoor& Door = Doors[Index];
	return Door.Amount != (Door.bOpening ? 1.f : 0.f);
}

bool UTowerSightComponent::ToggleDoor(int32 Index)
{
	if (!Doors.IsValidIndex(Index)) return false;
	FDoor& Door = Doors[Index];
	if (DoorMoving(Index)) return false;
	if (!Reachable(Door) || FVector2D::Distance(Eye, FVector2D(Door.Center)) > Reach ||
		(Door.bOpening && InThreshold(Door))) return false;
	Door.bOpening = !Door.bOpening;
	if (SlideSound.IsValid()) SlideSound->FadeOut(.025f, 0.f);
	SlideSound = UGameplayStatics::SpawnSound2D(this, Door.bOpening ? OpenSound.Get() : CloseSound.Get());
	return true;
}

bool UTowerSightComponent::GetDoorHint(FVector& Anchor, FString& Text) const
{
	const int32 Index = NearestDoor();
	if (Index == INDEX_NONE) return false;
	const FDoor& Door = Doors[Index];
	Anchor = Door.Center + FVector(0, 0, 110);
	if (Door.bOpening && InThreshold(Door)) return false;
	const int32 Room = Door.RoomIndex;
	const FString& Label = Room != INDEX_NONE ? Floor->Space.Rooms[Room].Label : Door.Id;
	Text = FString::Printf(TEXT("E    %s   %s"), Label.IsEmpty() ? TEXT("문") : *Label, Door.bOpening ? TEXT("닫기") : TEXT("열기"));
	return true;
}

int32 UTowerSightComponent::CurrentRoomIndex() const
{
	if (!HasFloor()) return INDEX_NONE;
	for (const TowerSpace::FLink& Link : Links)
	{
		if (Link.Contains(Eye)) return Link.RoomIndex;
	}
	return Floor->Space.FindRoomAt(Eye);
}

bool UTowerSightComponent::ConsumeFirstVisit()
{
	const bool bFirstVisit = bFirstVisitPending;
	bFirstVisitPending = false;
	return bFirstVisit;
}

FString UTowerSightComponent::CurrentRoomId() const
{
	const int32 Room = CurrentRoomIndex();
	return Room != INDEX_NONE ? Floor->Space.Rooms[Room].Id : FString();
}

bool UTowerSightComponent::InLinkedSpace() const
{
	return Links.ContainsByPredicate([this](const TowerSpace::FLink& Link) { return Link.Contains(Eye); });
}

const TowerSpace::FLink* UTowerSightComponent::FindLink(const FString& Id) const
{
	return Links.FindByPredicate([&Id](const TowerSpace::FLink& Link) { return Link.RoomId == Id; });
}

FBox UTowerSightComponent::CameraBounds(const FBox& Base) const
{
	FBox Area = Base;
	const int32 Room = CurrentRoomIndex();
	for (const TowerSpace::FLink& Link : Links)
	{
		if (!Link.bConnected || Room != Link.RoomIndex) continue;
		const FBox2D Extra = Link.Bounds();
		Area += FVector(Extra.Min, 0.);
		Area += FVector(Extra.Max, 0.);
	}
	return Area;
}

FString UTowerSightComponent::AreaName() const
{
	if (!HasFloor()) return TEXT("B1   /   정비 구역");
	const int32 Room = CurrentRoomIndex();
	if (Room != INDEX_NONE) return Floor->Space.Rooms[Room].AreaName;
	for (const FTowerArea& Area : Floor->Space.Areas)
	{
		if (Area.Bounds.IsInside(Eye)) return Area.Label;
	}
	return Floor->Space.DefaultArea;
}
