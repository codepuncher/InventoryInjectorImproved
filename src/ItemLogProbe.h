#pragma once

#include <string>
#include <string_view>

namespace RE
{
	struct ItemList;
}

namespace InventoryInjectorImproved::ItemLogProbe
{
#ifdef I5_FRAME_PROBE
	void Install();

	void NotePreLoad(std::string_view a_save);

	void NotePostLoad();

	void NoteNewGame();

	[[nodiscard]] std::string ListSizes(const RE::ItemList* a_list);
#else
	inline void Install() {}
	inline void NotePreLoad([[maybe_unused]] std::string_view a_save) {}
	inline void NotePostLoad() {}
	inline void NoteNewGame() {}
#endif
}
