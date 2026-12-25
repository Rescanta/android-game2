#include "UI/PhoneKeyboard.h"

#include "Framework/Application/SlateApplication.h"
#include "Game/LakeShotDirector.h"
#include "Player/FPSPlayerController.h"
#include "Widgets/Input/IVirtualKeyboardEntry.h"

namespace
{
	class FPhoneTextEntry : public IVirtualKeyboardEntry
	{
	public:
		TWeakObjectPtr<AFPSPlayerController> Player;
		FString Title;
		FString Text;

		virtual void SetTextFromVirtualKeyboard(const FText& InNewText, ETextEntryType TextEntryType) override
		{
			// Only OK counts: Cancel and the back button leave everything as it was.
			if (TextEntryType == ETextEntryType::TextEntryAccepted && Player.IsValid())
			{
				Player->SubmitTypedSoon(InNewText.ToString().TrimStartAndEnd());
			}
		}
		virtual void SetSelectionFromVirtualKeyboard(int InSelStart, int SelEnd) override {}
		virtual FText GetText() const override { return FText::FromString(Text); }
		virtual bool GetSelection(int& OutSelStart, int& OutSelEnd) override { return false; }
		virtual FText GetHintText() const override { return FText::FromString(Title); }
		virtual EKeyboardType GetVirtualKeyboardType() const override { return EKeyboardType::Keyboard_Default; }
		virtual FVirtualKeyboardOptions GetVirtualKeyboardOptions() const override { return FVirtualKeyboardOptions(); }
		virtual bool IsMultilineEntry() const override { return false; }
	};

	/** The engine only keeps a weak pointer to it. */
	TSharedPtr<FPhoneTextEntry> PhoneEntry;
}

bool PhoneKeyboard::IsShown()
{
	return PLATFORM_ANDROID || ALakeShotDirector::IsRequested();
}

void PhoneKeyboard::Open(AFPSPlayerController* Player, const FString& Title, const FString& Text)
{
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}
	PhoneEntry = MakeShared<FPhoneTextEntry>();
	PhoneEntry->Player = Player;
	PhoneEntry->Title = Title;
	PhoneEntry->Text = Text;
	FSlateApplication::Get().ShowVirtualKeyboard(true, 0, PhoneEntry);
}
