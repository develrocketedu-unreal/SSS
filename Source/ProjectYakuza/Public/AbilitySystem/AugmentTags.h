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
}