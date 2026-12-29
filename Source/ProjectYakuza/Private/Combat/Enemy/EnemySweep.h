#pragma once

#include "CoreMinimal.h"

namespace EnemySweep
{
	// Sphere against a vertical capsule in its local frame. 2 means no hit in [0,1].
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
			return A > 0 && B < 0 && D >= 0 ? C / (-B + FMath::Sqrt(D)) : 2.;
		};
		const FVector Axis(0, 0, AxisHalf);
		const double Side = Entry({Start.X, Start.Y, 0}, {Delta.X, Delta.Y, 0});
		if (Side <= 1 && FMath::Abs(Start.Z + Side * Delta.Z) <= AxisHalf)
		{
			return Side;
		}
		return FMath::Min(Entry(Start + Axis, Delta), Entry(Start - Axis, Delta));
	}
}
