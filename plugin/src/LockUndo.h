#pragma once

namespace ClaudeChat
{
	// Decides when the plugin cancels SKSE Menu Framework's freeze and blur, and when it puts
	// back what it took, so the framework's blur count stays balanced.
	//
	// The framework, whenever a window that takes the keyboard is open, freezes the game and,
	// only if its Blur Background option is on, blurs the background. It acts once, when its
	// lock state changes: IncrementBlurCount on lock (only with that option on),
	// DecrementBlurCount on unlock. Its GameLock::SetState locks after the HUD-element callbacks
	// run and before windows render.
	//
	// So each frame the caller does, in this order:
	//   1. FrameStart(typing) in the HUD-element callback, before SetState.
	//   2. InWindow() from our window's render, after SetState.
	// This class says only WHEN to take and give back; the caller decides what. Since the
	// blur and the freeze may not have been put on at all (the option off, or another framework
	// window locked first), the caller takes only what rose this frame and gives back only that.
	class LockUndo
	{
	public:
		// Call at the start of every framework frame, in the HUD-element callback, before
		// GameLock::SetState. typing: our window is open and BlockUserInput is set, i.e. what
		// SetState will see this frame.
		// Returns true when the caller gives back whatever its take took (possibly nothing). That
		// is at the first frame that is not typing after a take, whatever ended typing: a switch
		// to watching, our own close, or a close we didn't cause. The framework unlocks on that
		// frame and decrements, so giving back a blur the take removed keeps the count balanced.
		bool FrameStart(bool typing) noexcept;

		// Call from our window's render, after SetState. Returns true when the caller may take the
		// freeze and blur away: clear Main::freezeTime if the framework just set it, and call
		// DecrementBlurCount once if the blur count just rose. It is true only on the first render
		// of a stretch of typing, and only when the framework had already locked, i.e. FrameStart
		// saw typing this frame. A window that is closed doesn't render, so it never calls this.
		bool InWindow() noexcept;

		// True while we hold a take that has not been given back.
		bool Taken() const noexcept;

	private:
		bool _typingThisFrame = false;
		bool _taken = false;
	};
}
