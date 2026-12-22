#include "KeyGuardHook.h"

#include "KeyGuard.h"

namespace ClaudeChat::KeyGuardHook
{
	namespace
	{
		TypingFn g_typing = nullptr;
		KeyGuard g_guard;  // main thread only (the thunk)

		void Thunk(RE::BSTEventSource<RE::InputEvent*>* a_dispatcher, RE::InputEvent** a_events);
		REL::Relocation<decltype(Thunk)> g_original;

		void Thunk(RE::BSTEventSource<RE::InputEvent*>* a_dispatcher, RE::InputEvent** a_events)
		{
			if (a_events) {
				const bool typing = g_typing();
				for (auto event = *a_events; event; event = event->next) {
					if (event->GetEventType() != RE::INPUT_EVENT_TYPE::kButton) {
						continue;
					}
					const auto button = event->AsButtonEvent();
					if (!button || button->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
						continue;
					}
					auto& data = button->GetRuntimeData();
					data.heldDownSecs = g_guard.Adjust(typing, button->GetIDCode(), data.value, data.heldDownSecs);
				}
			}
			g_original(a_dispatcher, a_events);
		}
	}

	bool Install(TypingFn typing)
	{
		if (!typing) {
			return false;
		}
		g_typing = typing;
		// The call that hands the frame's input events to the game's sinks: the same call SKSE
		// Menu Framework and Wheeler hook.
		const REL::Relocation<std::uintptr_t> caller{ REL::RelocationID(67315, 68617) };
		SKSE::AllocTrampoline(14);
		g_original = SKSE::GetTrampoline().write_call<5>(caller.address() + 0x7B, Thunk);
		return true;
	}
}
