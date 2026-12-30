// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

using UnrealBuildTool;

public class ProjectYakuza : ModuleRules
{
	public ProjectYakuza(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"NavigationSystem",
			// 공개 대상 타입에 필요한 엔티티 핸들만 노출하고 실행과 표현 모듈은 내부에서 사용한다.
			"MassCore",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"GameplayAbilities",
			"GameplayTags",
			"Niagara",
			"UMG",
			"Slate"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { "SlateCore", "MassEntity", "MassRepresentation" });

		PublicIncludePaths.AddRange(new string[] {
			"ProjectYakuza",
			"ProjectYakuza/Variant_Strategy",
			"ProjectYakuza/Variant_Strategy/UI",
			"ProjectYakuza/Variant_TwinStick",
			"ProjectYakuza/Variant_TwinStick/AI",
			"ProjectYakuza/Variant_TwinStick/Gameplay",
			"ProjectYakuza/Variant_TwinStick/UI"
		});

		// PIE 생명주기 검사는 에디터에서만 사용한다.
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("UnrealEd");
		}

		// 패키지에서도 체력바 원본을 UFS로 읽는다.
		RuntimeDependencies.Add("$(ProjectDir)/Content/UI/Vitals/Frame.png", StagedFileType.UFS);

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
