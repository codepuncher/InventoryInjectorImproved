#pragma once

#include <cstdint>

namespace InventoryInjectorImproved
{
	inline bool InGameCode(std::uintptr_t a_address)
	{
		const auto text = REL::Module::get().segment(REL::Segment::textx);

		return a_address >= text.address() && a_address < text.address() + text.size();
	}

}
