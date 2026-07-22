#pragma once

#include "CoreMinimal.h"
#include "RetroEnvironmentActor.h"

namespace RetroEnvironmentMath
{
	inline float HeightDensityIntegral(float SegmentLength, float StartHeight, float RayDirectionZ,
		float BaseHeight, float HeightFalloff)
	{
		const double Length = FMath::Max(static_cast<double>(SegmentLength), 0.0);
		if (Length <= 0.0)
		{
			return 0.f;
		}

		const double K = FMath::Max(static_cast<double>(HeightFalloff), 0.0) / 1000.0;
		if (K <= UE_DOUBLE_SMALL_NUMBER)
		{
			return static_cast<float>(Length);
		}

		const double StartExponent = FMath::Clamp(-K * (static_cast<double>(StartHeight) - BaseHeight), -80.0, 80.0);
		const double StartDensity = FMath::Exp(StartExponent);
		const double Delta = K * static_cast<double>(RayDirectionZ) * Length;
		const double AverageScale = FMath::Abs(Delta) < 1.e-5
			? 1.0
			: (1.0 - FMath::Exp(-FMath::Clamp(Delta, -80.0, 80.0))) / Delta;
		return static_cast<float>(FMath::Min(Length * StartDensity * AverageScale, 1.e12));
	}

	inline float EvaluateFogFactor(ERetroFogMode Mode, float EffectiveLength, float LinearSpan,
		float Density, float MaxOpacity)
	{
		const float Length = FMath::Max(EffectiveLength, 0.f);
		float Fog = 0.f;
		switch (Mode)
		{
		case ERetroFogMode::Linear:
			Fog = FMath::Clamp(Length / FMath::Max(LinearSpan, 1.f), 0.f, 1.f);
			break;
		case ERetroFogMode::ExponentialSquared:
		{
			const float X = FMath::Max(Density, 0.f) * Length / 10000.f;
			Fog = 1.f - FMath::Exp(-(X * X));
			break;
		}
		case ERetroFogMode::Exponential:
		default:
		{
			const float X = FMath::Max(Density, 0.f) * Length / 10000.f;
			Fog = 1.f - FMath::Exp(-X);
			break;
		}
		}
		return FMath::Clamp(Fog * FMath::Clamp(MaxOpacity, 0.f, 1.f), 0.f, 1.f);
	}
}
