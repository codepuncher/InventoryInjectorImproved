#pragma once

#ifdef I5_FRAME_PROBE
#	include "FrameSpike.h"

#	include <optional>
#endif

namespace InventoryInjectorImproved::MenuOpenProbe
{
#ifdef I5_FRAME_PROBE
	void Install();

	void OnFrame(const FrameRecord& a_frame, double a_nowMs);

	void Reset();

	[[nodiscard]] std::optional<double> OffThreadStart();

	void NoteOffThread(Bucket a_bucket, std::optional<double> a_startMs);
#else
	inline void Install() {}
#endif
}
