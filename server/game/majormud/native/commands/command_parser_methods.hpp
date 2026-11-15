#pragma once

namespace wccmmud
{

    // These return the command number written through the DLL's first argument.
    int parse_p_command(const char *command);
    int parse_r_command(const char *command);
    int parse_s_command(const char *command);
    int parse_t_command(const char *command);
    int parse_u_command(const char *command);
    int parse_w_command(const char *command);

} // namespace wccmmud
