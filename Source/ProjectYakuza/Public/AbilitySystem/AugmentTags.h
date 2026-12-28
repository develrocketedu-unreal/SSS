#pragma once

#include "NativeGameplayTags.h"

/**
 * 인게임 증강 시스템에서 사용하는 네이티브 GameplayTag.
 *
 * 증강 효과의 수치 전달, 보유 상태 및 시너지 조건에
 * 필요한 태그를 관리한다.
 */
namespace AugmentTags
{
    // 공격속도 증강 효과에 전달할 배율.
    // 1.2 = 공격속도 20% 증가
    UE_DECLARE_GAMEPLAY_TAG_EXTERN(AttackSpeedMultiplier);

    // 최대 체력 증강 효과에 전달할 추가 체력량.
    // 예: 20 = 최대 체력 20 증가.
    UE_DECLARE_GAMEPLAY_TAG_EXTERN(MaxHealthBonus);

    // 체력 재생 증강의 주기당 회복량.
    // 예: 2 = 주기마다 체력 2 회복.
    UE_DECLARE_GAMEPLAY_TAG_EXTERN(HealthRegen);
}