#pragma once

#include "CoreMinimal.h"

namespace EnemySweep
{
	// 정규화된 이동 구간 [0, 1] 밖의 값은 충돌 없음으로 구분한다.
	inline constexpr double NoHit = 2.;

	// 수직 캡슐 기준으로 이동 구의 첫 접촉 시각을 구한다.
	inline double FirstHit(FVector Start, FVector Delta, double Radius, double AxisHalf)
	{
		const auto Entry = [Radius](FVector P, FVector V)
		{
			const double C = P.SizeSquared() - Radius * Radius;
			const double B = P.Dot(V);
			const double A = V.SizeSquared();
			const double D = B * B - A * C;
			if (C <= 0.)
			{
				return 0.;
			}
			return A > 0 && B < 0 && D >= 0 ? C / (-B + FMath::Sqrt(D)) : NoHit;
		};
		const FVector Axis(0, 0, AxisHalf);
		const double Side = Entry({Start.X, Start.Y, 0}, {Delta.X, Delta.Y, 0});
		if (Side <= 1 && FMath::Abs(Start.Z + Side * Delta.Z) <= AxisHalf)
		{
			return Side;
		}
		return FMath::Min(Entry(Start + Axis, Delta), Entry(Start - Axis, Delta));
	}

	// 수직 캡슐 두 개의 반경과 중심축 길이를 합쳐 같은 교차 계산을 재사용한다.
	struct FPlayerContact
	{
		double Time = 1.;
		FVector Normal = FVector::ZeroVector;

		void Consider(FVector RelativeStart, FVector Delta, double RadiusSum, double HalfHeightSum)
		{
			const double Axis = HalfHeightSum - RadiusSum;
			const double T = FirstHit(RelativeStart, Delta, RadiusSum, Axis);
			if (T >= Time)
			{
				return;
			}
			const FVector Outward = (RelativeStart + Delta * T).GetSafeNormal2D();
			// 이미 겹쳤다면 더 깊이 들어가는 이동만 막아 옆이나 바깥으로 빠져나갈 수 있게 한다.
			if (Delta.Dot(Outward) < -UE_KINDA_SMALL_NUMBER)
			{
				Time = T;
				Normal = Outward;
			}
		}
	};
}
