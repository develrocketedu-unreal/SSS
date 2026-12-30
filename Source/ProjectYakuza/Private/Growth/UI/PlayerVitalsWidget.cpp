#include "Growth/UI/PlayerVitalsWidget.h"

#include "Growth/GrowthComponent.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

void UPlayerVitalsWidget::NativeConstruct()
{
	// HUD가 클릭을 가로채지 않도록 한다. 프레임은 인스턴스당 한 번 읽는다.
    SetVisibility(ESlateVisibility::HitTestInvisible);
    ForceVolatile(true);
    if (!Frame)
        Frame=FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir()/TEXT("UI/Vitals/Frame.png"));
    Super::NativeConstruct();

	// 위젯이 재생성되더라도 기존 이벤트가 중복 등록되지 않도록 정리한다.
	UnbindPlayer();

	APlayerController* Controller = GetOwningPlayer();

	if (!IsValid(Controller))
	{
		ClearVitals();
		OnVitalsUnavailable();
		return;
	}

	BoundController = Controller;

	// 리스폰이나 캐릭터 교체가 발생하면 새 플레이어에 다시 연결한다.
	PawnChangedHandle =
	    Controller->GetOnNewPawnNotifier().AddUObject(this, &UPlayerVitalsWidget::HandlePawnChanged);

	// 위젯이 생성되기 전에 이미 플레이어가 존재할 수 있으므로
	// 현재 조종 중인 Pawn에도 즉시 연결한다.
	BindAttributes(Controller->GetPawn());
}

void UPlayerVitalsWidget::BindAttributes(APawn* Pawn)
{
	// 이전 플레이어의 체력 변경 이벤트부터 해제한다.
	UnbindAttributes();

	if (!IsValid(Pawn))
	{
		ClearVitals();
		OnVitalsUnavailable();
		return;
	}

	// GAS의 기존 ASC 조회 기능을 사용한다.
	// 특정 플레이어 캐릭터 클래스에 직접 의존하지 않는다.
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);

	if (!IsValid(ASC))
	{
		ClearVitals();
		OnVitalsUnavailable();
		return;
	}

	const FGameplayAttribute HealthAttribute = UBaseAttributeSet::GetHealthAttribute();

	const FGameplayAttribute MaxHealthAttribute = UBaseAttributeSet::GetMaxHealthAttribute();

	// ASC가 존재해도 필요한 AttributeSet이 없을 수 있다.
	if (!ASC->HasAttributeSetForAttribute(HealthAttribute) ||
	    !ASC->HasAttributeSetForAttribute(MaxHealthAttribute))
	{
		ClearVitals();
		OnVitalsUnavailable();
		return;
	}

	BoundASC = ASC;

	// 피격 및 회복으로 인한 현재 체력 변경을 감지한다.
	HealthChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(HealthAttribute)
	                          .AddUObject(this, &UPlayerVitalsWidget::HandleAttributeChanged);

	// 복합 장갑 등의 효과로 인한 최대 체력 변경을 감지한다.
	MaxHealthChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(MaxHealthAttribute)
	                             .AddUObject(this, &UPlayerVitalsWidget::HandleAttributeChanged);

	// 변경 이벤트가 발생하기 전에도 정확한 초기 체력을 표시한다.
	RefreshVitals(true);
}

void UPlayerVitalsWidget::RefreshVitals(bool bInitialSync)
{
	UAbilitySystemComponent* ASC = BoundASC.Get();

	if (!IsValid(ASC))
	{
		ClearVitals();
		OnVitalsUnavailable();
		return;
	}

	// GameplayEffect가 반영된 현재 Attribute 값을 조회한다.
	const float Health = ASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute());

	const float MaxHealth = ASC->GetNumericAttribute(UBaseAttributeSet::GetMaxHealthAttribute());

	// 비정상적인 값이나 0으로 나누는 상황을 방지한다.
	if (!FMath::IsFinite(Health) || !FMath::IsFinite(MaxHealth) || MaxHealth <= 0.0f)
	{
		ClearVitals();
		OnVitalsUnavailable();
		return;
	}

	// 표시 범위를 제한한다.
	// 실제 GAS Attribute 값은 변경하지 않는다.
	const float DisplayHealth = FMath::Clamp(Health, 0.0f, MaxHealth);

	const float HealthRatio = DisplayHealth / MaxHealth;

#if WITH_DEV_AUTOMATION_TESTS

	// 실제 Blueprint 이벤트에 전달될 값을 테스트에서도 확인한다.
	// 테스트에서 관측 함수를 등록한 경우에만 실행한다.
	if (VitalsTestObserver)
	{
		VitalsTestObserver(DisplayHealth, MaxHealth, HealthRatio, bInitialSync);
	}

#endif // WITH_DEV_AUTOMATION_TESTS

	// 실제 체력바와 애니메이션 처리는 Blueprint에서 수행한다.
	PresentVitals(DisplayHealth, MaxHealth, bInitialSync);
	OnVitalsChanged(DisplayHealth, MaxHealth, HealthRatio, bInitialSync);
}

void UPlayerVitalsWidget::HandleAttributeChanged(const FOnAttributeChangeData& ChangeData)
{
	// 현재 체력과 최대 체력 중 하나가 변경되더라도
	// 두 값을 다시 조회해 최신 체력 비율을 표시한다.
	RefreshVitals(false);
}

void UPlayerVitalsWidget::HandlePawnChanged(APawn* NewPawn)
{
	// 기존 연결 정리와 새로운 플레이어 연결은
	// BindAttributes에서 공통으로 처리한다.
	BindAttributes(NewPawn);
}

void UPlayerVitalsWidget::UnbindAttributes()
{
	if (UAbilitySystemComponent* ASC = BoundASC.Get())
	{
		// 이 위젯이 등록한 현재 체력 이벤트만 제거한다.
		if (HealthChangedHandle.IsValid())
		{
			ASC->GetGameplayAttributeValueChangeDelegate(UBaseAttributeSet::GetHealthAttribute())
			    .Remove(HealthChangedHandle);
		}

		// 이 위젯이 등록한 최대 체력 이벤트만 제거한다.
		if (MaxHealthChangedHandle.IsValid())
		{
			ASC->GetGameplayAttributeValueChangeDelegate(UBaseAttributeSet::GetMaxHealthAttribute())
			    .Remove(MaxHealthChangedHandle);
		}
	}

	// ASC가 이미 파괴된 경우에도 내부 참조와 핸들을 정리한다.
	HealthChangedHandle.Reset();
	MaxHealthChangedHandle.Reset();
	BoundASC.Reset();
}

void UPlayerVitalsWidget::UnbindPlayer()
{
	// 현재 연결된 GAS 이벤트를 해제한다.
	UnbindAttributes();

	if (APlayerController* Controller = BoundController.Get())
	{
		// 플레이어 교체 이벤트 구독을 해제한다.
		if (PawnChangedHandle.IsValid())
		{
			Controller->GetOnNewPawnNotifier().Remove(PawnChangedHandle);
		}
	}

	PawnChangedHandle.Reset();
	BoundController.Reset();
}

void UPlayerVitalsWidget::NativeDestruct()
{
	// 위젯 제거 후에도 기존 플레이어의 이벤트를
	// 계속 수신하는 문제를 방지한다.
	UnbindPlayer();

	Super::NativeDestruct();
}

void UPlayerVitalsWidget::ClearVitals()
{
    HP=Cap=OldRatio=0;
}

void UPlayerVitalsWidget::PresentVitals(float Current,float Maximum,bool bFirst)
{
    // 최초 동기화와 최대 체력 변경은 피해로 연출하지 않는다.
    if (Maximum<=0) { ClearVitals(); return; }
    const float Next=FMath::Clamp(Current,0.f,Maximum);
    if (!bFirst && Next==HP && Maximum==Cap) return;
    OldRatio=(!bFirst && Cap==Maximum) ? HP/Cap : Next/Maximum;
    HP=Next;
    Cap=Maximum;
    ChangedAt=FPlatformTime::Seconds();
}

int32 UPlayerVitalsWidget::NativePaint(const FPaintArgs& Args,const FGeometry& G,const FSlateRect& Clip,
 FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& Style,bool Enabled) const
{
    Layer=Super::NativePaint(Args,G,Clip,Out,Layer,Style,Enabled);
    if (Cap<=0 || !Frame) return Layer;
    const FVector2D Size=G.GetLocalSize();
    const float S=FMath::Min(Size.X/1920.,Size.Y/1080.)*.245f;
    if (S<=0) return Layer;
    // 2172x724 원본의 투명 여백은 UV로 잘라낸다. 실제 프레임 높이는 200px.
    auto Geo=[&](float X,float Y,float W,float H){
        return G.ToPaintGeometry(FVector2f(W*S,H*S),FSlateLayoutTransform(
            FVector2f(Size.X*.043f+X*S,Size.Y*.95f-(200-Y)*S)));
    };
    auto Rect=[&](float X,float Y,float W,float H,FLinearColor Color){
        if(W>0) FSlateDrawElement::MakeBox(Out,++Layer,Geo(X,Y,W,H),
            FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,Color);
    };
    // 수치가 바뀌는 즉시 본 게이지를 갱신하고 차이만 짧게 표시한다.
    const float Ratio=HP/Cap;
    const float Age=FPlatformTime::Seconds()-ChangedAt;
    const float T=FMath::Clamp(1.f-Age/.35f,0.f,1.f);
    const float W=1724;
    Rect(89,56,233,91,FLinearColor(.009f,.014f,.023f));
    Rect(354,55,1739,94,FLinearColor(.004f,.006f,.009f));
    Rect(361,56,W*Ratio,91,FLinearColor(.64f,.012f,.015f));
    Rect(361,56,W*Ratio,31,FLinearColor(1,.045f,.04f));
    if(OldRatio>Ratio)
        Rect(361+W*Ratio,56,W*(OldRatio-Ratio)*T,91,FLinearColor(1,.36f,.06f));
    else if(T>0)
        Rect(361+W*OldRatio,56,W*(Ratio-OldRatio),91,FLinearColor(.08f,1,.32f,T));

    // 저체력 경고는 프레임 끝만 밝히고 게이지 너비는 고정한다.
    FSlateBrush Brush;
    Brush.SetResourceObject(Frame);
    Brush.DrawAs=ESlateBrushDrawType::Image;
    Brush.SetUVRegion(FBox2f(FVector2f(0,262.f/724),FVector2f(1,462.f/724)));
    FSlateDrawElement::MakeBox(Out,++Layer,Geo(0,0,2172,200),&Brush);
    if(Ratio<=.25f){
        FLinearColor Light(1,.012f,.01f,.7f+.3f*FMath::Sin(float(FPlatformTime::Seconds()*6.)));
        Rect(33,63,20,76,Light);
        Rect(2118,63,20,76,Light);
    }
    int32 Level=1;
    if(const APawn* P=GetOwningPlayerPawn())
        if(const auto* Growth=P->FindComponentByClass<UGrowthComponent>()) Level=Growth->GetLevel();
    // 숫자는 프레임과 독립적으로 가운데 정렬한다.
    auto Label=[&](FString Text,float Center,float Limit){
        auto Font=FCoreStyle::GetDefaultFontStyle("Bold",FMath::Max(1,FMath::RoundToInt(62*S)));
        Font.OutlineSettings.OutlineSize=FMath::Max(1,FMath::RoundToInt(7*S));
        auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        FVector2D Ext=Measure->Measure(Text,Font);
        if(Ext.X>Limit*S){
            Font.Size=FMath::Max(1,FMath::FloorToInt(Font.Size*Limit*S/Ext.X));
            Ext=Measure->Measure(Text,Font);
        }
        FSlateDrawElement::MakeText(Out,++Layer,Geo(Center-Ext.X/(2*S),101-Ext.Y/(2*S),Ext.X/S,Ext.Y/S),Text,Font);
    };
    Label(FString::Printf(TEXT("LV.%d"),Level),205,208);
    Label(FString::Printf(TEXT("%d / %d"),FMath::CeilToInt(HP),FMath::CeilToInt(Cap)),1223,1600);
    return Layer;
}
