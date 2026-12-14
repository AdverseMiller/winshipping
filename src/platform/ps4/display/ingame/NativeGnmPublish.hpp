#pragma once

#include "platform/ps4/display/ingame/GnmPublishPolicy.hpp"

namespace Winshipping::Ps4::Ingame {

// Inert PS4 callbacks for the strict Direct Garlic/Onion publish policy.
// The returned callbacks do not submit work or authorize a lease to retire.
GnmPublishOps makeNativeGnmPublishOps();

}
