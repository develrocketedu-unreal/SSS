#pragma once

#include "CoreMinimal.h"
#include "Combat/Enemy/EnemyTarget.h"

// 함수의 참조 매개변수로 사용하므로 전방 선언한다.
struct FProjectileData;
class UMassEnemySubsystem;

/**
 * 투사체의 충돌 후보 탐색 및 정렬을 담당한다.
 *
 * 기존 공간 분할 및 충돌 계산 기능을 재사용하며,
 * 실제 피해 적용과 투사체 생명주기는
 * ProjectileSubsystem에서 관리한다.
 */
namespace ProjectileCollision
{
	/**
	 * 투사체 이동 구간에서 발견한 Mass 충돌 후보.
	 *
	 * Mass Fragment의 주소를 직접 보관하지 않고
	 * 대상 식별 정보와 최초 충돌 시각만 저장한다.
	 */
	struct FMassHit
	{
		// 충돌한 Mass 적의 식별 정보.
		// 기존 GAS 및 Mass 공통 대상 구조를 재사용한다.
		FEnemyTarget Target;

		// 현재 이동 구간에서 최초로 충돌한 시각.
		// 0.0은 시작점, 1.0은 도착점을 의미한다.
		double Time = 0.0;
	};

	/**
	 * Mass 충돌 후보를 저장하는 임시 배열.
	 *
	 * 소수의 후보는 인라인 저장 공간을 사용하여
	 * 반복적인 동적 메모리 할당을 줄인다.
	 *
	 * 8개는 최대 충돌 수가 아니며,
	 * 초과하는 경우 필요한 만큼 확장된다.
	 */
	using FMassHitList = TArray<FMassHit, TInlineAllocator<8>>;

	/**
	 * 투사체 이동 구간과 충돌하는 Mass 적을 탐색한다.
	 *
	 * 사망한 적과 기존 피격 대상을 제외하고,
	 * 최초 충돌 시각이 빠른 순서로 결과를 정렬한다.
	 *
	 * 실제 피해 적용과 관통 횟수 차감은 수행하지 않는다.
	 *
	 * @param Mass        현재 월드의 Mass 적 서브시스템
	 * @param Projectile  현재 투사체의 런타임 데이터
	 * @param Start       이동 구간의 시작 위치
	 * @param End         이동 구간의 도착 위치
	 * @param Before      충돌 후보로 허용할 시각의 배타적 상한
	 * @param OutHits     충돌 후보를 저장할 출력 배열
	 */
	void CollectMassHits(const UMassEnemySubsystem& Mass, const FProjectileData& Projectile, const FVector& Start,
		const FVector& End, double Before, FMassHitList& OutHits);
}