#include "Growth/UI/AugmentCardWidget.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Styling/SlateBrush.h"

#define LOCTEXT_NAMESPACE "AugmentCardWidget"

void UAugmentCardWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 자식 Widget Blueprint에 필수 버튼이 정상적으로 연결됐는지 확인한다.
	if (!ensureMsgf(IsValid(SelectButton),
		TEXT("[AugmentCard] SelectButton is not bound.")))
	{
		return;
	}

	// 동일한 버튼 클릭 이벤트가 중복 등록되는 것을 방지한다.
	SelectButton->OnClicked.AddUniqueDynamic(
		this, &UAugmentCardWidget::HandleClicked);

	// 카드 데이터 설정 및 공개 연출이 완료되기 전에는 선택할 수 없다.
	SelectButton->SetIsEnabled(false);
}

void UAugmentCardWidget::SetCardData(const FAugmentCardData& InCardData)
{
	// 이전 후보의 선택 가능 상태가 다음 후보로 이어지지 않도록 한다.
	SetSelectable(false);

	// 실제 증강 보유 상태와 분리된 표시용 데이터를 보관한다.
	CardData = InCardData;

	// 유효하지 않은 데이터를 전달받은 경우 이전 카드 정보를 제거한다.
	if (CardData.Id.IsNone())
	{
		CardData = FAugmentCardData{};

		UE_LOG(LogTemp, Warning,TEXT("[AugmentCard] Invalid card data."));
	}

	// 유효하지 않은 경우에도 빈 데이터를 전달하여 이전 화면을 초기화한다.
	OnCardDataChanged(CardData);

	// 별도 DT 아이콘은 그대로 사용하고, 기본 아이콘의 첫 UV 칸에서 시트 규격을 읽는다.
	MotionIcon.Reset();
	MotionTime = 0.f;
	LastCell = INDEX_NONE;
	Hover = 0.f;
	if (SelectButton)
	{
		SelectButton->SetRenderTranslation(FVector2D::ZeroVector);
		SelectButton->SetRenderScale(FVector2D(1, 1));
	}
	if (!CardData.Id.IsNone() && CardData.Icon.IsNull())
	{
		if (UImage* Image = Cast<UImage>(GetWidgetFromName(CardData.Id)))
		{
			const FBox2f UV = Image->GetBrush().GetUVRegion();
			if (UV.bIsValid && UV.GetSize().X >= 1.f / 32 && UV.GetSize().X < 1.f
				&& UV.GetSize().Y >= 1.f / 32 && UV.GetSize().Y <= 1.f)
			{
				CellSize = UV.GetSize();
				MotionIcon = Image;
			}
		}
	}
}

void UAugmentCardWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
	Super::NativeTick(Geometry, DeltaSeconds);
	if (!SelectButton || IsDesignTime())
	{
		return;
	}

	// 호버는 버튼에만 적용해 선택창의 카드 등장 및 확정 변환과 합성한다.
	const float Target = bSelectable && SelectButton->IsHovered() ? 1.f : 0.f;
	if (Hover != Target)
	{
		Hover = FMath::FInterpTo(Hover, Target, DeltaSeconds, 14.f);
		const float Scale = 1.f + 0.025f * Hover;
		SelectButton->SetRenderScale(FVector2D(Scale, Scale));
		SelectButton->SetRenderTranslation(FVector2D(0, -8.f * Hover));
	}

	// 카드가 표시되는 동안에만 32fps로 UV를 바꾼다. 프레임별 에셋 로드는 없다.
	if (UImage* Image = MotionIcon.Get())
	{
		const int32 Columns = FMath::RoundToInt(1.f / CellSize.X);
		const int32 Cells = Columns * FMath::RoundToInt(1.f / CellSize.Y);
		MotionTime = FMath::Fmod(MotionTime + DeltaSeconds * 32.f, static_cast<float>(Cells));
		const int32 Cell = FMath::FloorToInt(MotionTime);
		if (Cell != LastCell)
		{
			LastCell = Cell;
			const FVector2f Start(CellSize.X * (Cell % Columns), CellSize.Y * (Cell / Columns));
			FSlateBrush Brush = Image->GetBrush();
			Brush.SetUVRegion(FBox2f(Start, Start + CellSize));
			Image->SetBrush(Brush);
		}
	}
}

void UAugmentCardWidget::SetSelectable(bool bInSelectable)
{
	// 데이터가 없거나 선택 버튼이 연결되지 않은 카드는 활성화하지 않는다.
	const bool bNewSelectable = bInSelectable && !CardData.Id.IsNone() && IsValid(SelectButton);

	// 실제 버튼의 입력 가능 상태를 동기화한다.
	if (IsValid(SelectButton))
	{
		SelectButton->SetIsEnabled(bNewSelectable);
	}

	// 기존 상태와 동일하면 불필요한 BP 이벤트 호출을 생략한다.
	if (bSelectable == bNewSelectable)
	{
		return;
	}

	bSelectable = bNewSelectable;

	// 활성화 및 비활성화에 따른 시각적 표현을 갱신한다.
	OnSelectableChanged(bSelectable);
}

void UAugmentCardWidget::HandleClicked()
{
	// 마우스 클릭과 키보드 선택이 동일한 검증 경로를 사용한다.
	RequestSelection();
}

void UAugmentCardWidget::RequestSelection()
{
	// 카드 공개 전이나 확정 처리 중에는 입력을 차단한다.
	if (!IsSelectable())
	{
		return;
	}

	// 선택 요청을 처리할 상위 위젯이 없으면 입력 상태를 유지한다.
	if (!OnCardSelected.IsBound())
	{
		UE_LOG(LogTemp, Warning,TEXT("[AugmentCard] Selection delegate is not bound."));

		return;
	}

	// 콜백 처리 중 카드 데이터가 변경될 수 있으므로 ID를 복사한다.
	const FName SelectedId = CardData.Id;

	// 임시 선택은 변경할 수 있다. 확정할 때 상위 선택창이 세 카드의 입력을 함께 잠근다.
	OnCardSelected.Broadcast(SelectedId);
}

FText UAugmentCardWidget::FormatValue(float Value, EAugmentValueFormat ValueFormat)
{
	// 잘못된 수치가 UI에 표시되는 것을 방지한다.
	if (!FMath::IsFinite(Value))
	{
		return FText::GetEmpty();
	}

	// 불필요한 소수점과 부동소수점 연산 오차가 노출되지 않도록 한다.
	FNumberFormattingOptions Options;

	Options.SetMinimumFractionalDigits(0);
	Options.SetMaximumFractionalDigits(2);

	switch (ValueFormat)
	{
	case EAugmentValueFormat::Flat:
	case EAugmentValueFormat::Currency:
		{
			// 고정 증가량 및 재화 지급량을 표시한다.
			const FText Number = FText::AsNumber(Value, &Options);

			return FText::Format(LOCTEXT("PositiveValue", "+{0}"),Number);
		}

	case EAugmentValueFormat::Multiplier:
		{
			// 배율을 증가율로 변환한다.
			// 예: 1.2배 → 20% 증가
			const FText Percent = FText::AsPercent(
				Value - 1.0f, &Options);

			return FText::Format(LOCTEXT("PositiveMultiplier", "+{0}"),Percent);
		}

	case EAugmentValueFormat::Percent:
		{
			// 비율을 백분율로 변환한다.
			// 예: 최대 체력 회복 비율 0.3 → 30%
			return FText::AsPercent(Value, &Options);
		}

	case EAugmentValueFormat::PerSecond:
		{
			// 초당 적용되는 효과 수치를 표시한다.
			const FText Number = FText::AsNumber(Value, &Options);

			return FText::Format(LOCTEXT("ValuePerSecond", "+{0}/초"),Number);
		}

	case EAugmentValueFormat::None:
	default:
		return FText::GetEmpty();
	}
}

#undef LOCTEXT_NAMESPACE
