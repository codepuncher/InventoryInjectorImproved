#pragma once

namespace RE
{
	class GFxMovieView;
}

namespace InventoryInjectorImproved::ListStepProbe
{
#ifdef I5_FRAME_PROBE
	void Install(RE::GFxMovieView* a_view);
#else
	inline void Install([[maybe_unused]] RE::GFxMovieView* a_view) {}
#endif
}
