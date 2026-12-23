#include "TowerRun.h"

#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

namespace TowerGraphics
{
	constexpr TCHAR Section[] = TEXT("Tower.Graphics");
	constexpr int32 Balanced = 1;
	// The launch option is temporary. A manual selection wins for this process,
	// including when OpenLevel creates the next run.
	bool bPlayerSelectedPreset = false;

	struct FPreset
	{
		float Percentage;
		float MaxResolution;
		int32 Shadows;
		int32 Cascades;
		int32 ShadowSize;
		int32 Bloom;
		int32 AmbientOcclusion;
		int32 TemporalAA;
	};

	// UE caps the 3D pixel count at the equivalent 16:9 resolution, including
	// after a window resize. The HUD and Slate phone still use the full viewport.
	constexpr FPreset Presets[] = {
		{62.5f,  720.f, 0, 1,  512, 0, 0, 0},
		{80.f,  1080.f, 3, 2, 1536, 3, 1, 1},
		{100.f,    0.f, 5, 4, 2048, 5, 1, 2}
	};

	template<typename T>
	void Set(const TCHAR* Name, T Value)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name))
			Variable->Set(Value, ECVF_SetByGameOverride);
	}
}

void UTowerRun::InitializeGraphics()
{
	// Renderer CVars also affect other viewports when running inside the editor.
	if (GIsEditor || !FApp::CanEverRender()) return;
	int32 Index = INDEX_NONE;
	if (!GConfig->GetInt(TowerGraphics::Section, TEXT("Preset"), Index, GGameUserSettingsIni)
		|| Index < 0 || Index >= UE_ARRAY_COUNT(TowerGraphics::Presets))
	{
		Index = TowerGraphics::Balanced;
	}
	if (!TowerGraphics::bPlayerSelectedPreset && FParse::Param(FCommandLine::Get(), TEXT("TowerPerformance"))) Index = 0;
	ApplyGraphics(Index, false);
}

void UTowerRun::ApplyGraphics(int32 Index, bool bSave)
{
	if (GIsEditor || !FApp::CanEverRender() || Index < 0 || Index >= UE_ARRAY_COUNT(TowerGraphics::Presets)) return;
	const TowerGraphics::FPreset& Preset = TowerGraphics::Presets[Index];
	GraphicsPreset = Index;
	TowerGraphics::Set(TEXT("r.ScreenPercentage"), Preset.Percentage);
	TowerGraphics::Set(TEXT("r.ScreenPercentage.MaxResolution"), Preset.MaxResolution);
	TowerGraphics::Set(TEXT("r.ShadowQuality"), Preset.Shadows);
	TowerGraphics::Set(TEXT("r.Shadow.CSM.MaxCascades"), Preset.Cascades);
	TowerGraphics::Set(TEXT("r.Shadow.MaxCSMResolution"), Preset.ShadowSize);
	TowerGraphics::Set(TEXT("r.BloomQuality"), Preset.Bloom);
	TowerGraphics::Set(TEXT("r.AmbientOcclusionLevels"), Preset.AmbientOcclusion);
	TowerGraphics::Set(TEXT("r.TemporalAA.Quality"), Preset.TemporalAA);
	if (bSave)
	{
		TowerGraphics::bPlayerSelectedPreset = true;
		GConfig->SetInt(TowerGraphics::Section, TEXT("Preset"), Index, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}
