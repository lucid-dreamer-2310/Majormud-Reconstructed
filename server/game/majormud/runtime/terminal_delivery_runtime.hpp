#pragma once

namespace wccmmud::runtime
{
    struct PlayerCommandHost;
    // Bind tell_user to stable terminal peers and the two explicit output services.
    // The standalone host uses BBS terminals; remote packet/VT services are unbound.
    void bindNativeTerminalDelivery(PlayerCommandHost &host);
} // namespace wccmmud::runtime
