#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RetroEnvironmentActor.h"
#include "RetroEnvironmentMath.h"
#include "RetroEnvironmentShader.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRetroEnvironmentMathTest,
	"RetroLighting.Environment.Math",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRetroEnvironmentMathTest::RunTest(const FString& Parameters)
{
	using namespace RetroEnvironmentMath;

	TestEqual(TEXT("Linear starts clear"),
		EvaluateFogFactor(ERetroFogMode::Linear, 0.f, 10000.f, 1.f, 0.95f), 0.f);
	TestEqual(TEXT("Linear reaches max opacity"),
		EvaluateFogFactor(ERetroFogMode::Linear, 10000.f, 10000.f, 1.f, 0.95f), 0.95f);
	TestTrue(TEXT("Exponential reaches 1-e^-1 at 10,000 cm"), FMath::IsNearlyEqual(
		EvaluateFogFactor(ERetroFogMode::Exponential, 10000.f, 1.f, 1.f, 1.f),
		1.f - FMath::Exp(-1.f), 1.e-5f));
	TestTrue(TEXT("Exp squared reaches 1-e^-1 at X=1"), FMath::IsNearlyEqual(
		EvaluateFogFactor(ERetroFogMode::ExponentialSquared, 10000.f, 1.f, 1.f, 1.f),
		1.f - FMath::Exp(-1.f), 1.e-5f));
	TestTrue(TEXT("Exp squared is lighter than exp before X=1"),
		EvaluateFogFactor(ERetroFogMode::ExponentialSquared, 5000.f, 1.f, 1.f, 1.f) <
		EvaluateFogFactor(ERetroFogMode::Exponential, 5000.f, 1.f, 1.f, 1.f));

	TestTrue(TEXT("Zero height falloff equals uniform distance"), FMath::IsNearlyEqual(
		HeightDensityIntegral(2500.f, 1000.f, 0.5f, 0.f, 0.f), 2500.f, 1.e-3f));
	TestTrue(TEXT("Horizontal height ray uses its starting density"), FMath::IsNearlyEqual(
		HeightDensityIntegral(1000.f, 1000.f, 0.f, 0.f, 1.f),
		1000.f * FMath::Exp(-1.f), 1.e-2f));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRetroEnvironmentSettingsTest,
	"RetroLighting.Environment.Settings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRetroEnvironmentSettingsTest::RunTest(const FString& Parameters)
{
	FRetroEnvironmentRenderSettings Settings;
	Settings.bActive = true;
	Settings.bSkyEnabled = false;
	Settings.bFogEnabled = true;
	Settings.bHeightFogEnabled = true;
	Settings.SkyIntensity = -1.f;
	Settings.GradientExponent = 0.f;
	Settings.SkyFogAmount = 2.f;
	Settings.SkyFogHorizonFalloff = 0.f;
	Settings.StartDistance = -100.f;
	Settings.EndDistance = -200.f;
	Settings.FogDensity = -1.f;
	Settings.MaxOpacity = 2.f;
	Settings.HeightFalloff = -1.f;
	Settings.Sanitize();

	TestTrue(TEXT("Fog-only settings remain active"), Settings.bActive);
	TestTrue(TEXT("Height fog remains enabled with fog"), Settings.bHeightFogEnabled);
	TestEqual(TEXT("Negative sky intensity clamps"), Settings.SkyIntensity, 0.f);
	TestEqual(TEXT("Gradient exponent has safe minimum"), Settings.GradientExponent, 0.01f);
	TestEqual(TEXT("Sky fog amount clamps"), Settings.SkyFogAmount, 1.f);
	TestEqual(TEXT("Horizon exponent has safe minimum"), Settings.SkyFogHorizonFalloff, 0.01f);
	TestEqual(TEXT("Start distance clamps"), Settings.StartDistance, 0.f);
	TestEqual(TEXT("End remains after start"), Settings.EndDistance, 1.f);
	TestEqual(TEXT("Density clamps"), Settings.FogDensity, 0.f);
	TestEqual(TEXT("Opacity clamps"), Settings.MaxOpacity, 1.f);
	TestEqual(TEXT("Height falloff clamps"), Settings.HeightFalloff, 0.f);

	const FRetroEnvironmentRenderSettings Missing = MakeRetroEnvironmentRenderSettings(nullptr);
	TestFalse(TEXT("Missing environment produces an inactive snapshot"), Missing.bActive);

	ARetroEnvironment* Environment = NewObject<ARetroEnvironment>();
	Environment->SkyMode = ERetroSkyMode::Cubemap;
	Environment->SkyCubemap = nullptr;
	TestEqual(TEXT("Missing cubemap resolves to procedural"),
		Environment->GetEffectiveSkyMode(false), ERetroSkyMode::Procedural);
	Environment->bEnabled = false;
	TestFalse(TEXT("Disabled environment produces an inactive snapshot"),
		MakeRetroEnvironmentRenderSettings(Environment).bActive);

	return true;
}

#endif
