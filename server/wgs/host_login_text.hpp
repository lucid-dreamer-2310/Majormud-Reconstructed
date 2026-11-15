#pragma once

// The host login's text, from Worldgroup 3.3's WGSMAJOR.MSG (logon) and WGSSUP.MSG (signup), as the server
// sends it: message-file field markers removed and line ends as CR LF. Each comment names the message.
// printf-style fields: %s is a User-ID, %d a length.

namespace wccmmud::host::text
{
    // ENTUSID
    inline constexpr const char *kEnterUserId = "\x1b[0;1;32m\r\n"
                                                "If you already have a User-ID on this\r\n"
                                                "system, type it in and press ENTER.\r\n"
                                                "Otherwise type \"\x1b[36mnew\x1b[32m\": ";
    // UIDNOG
    inline constexpr const char *kNoSuchUserId = "\x1b[0m\r\n"
                                                 "\x1b[1;35mSorry, no such User-ID exists in our\r\n"
                                                 "database.  Maybe you mistyped it?\r\n"
                                                 "\r\n"
                                                 "\x1b[32mIf you already have a User-ID on this\r\n"
                                                 "system, type it in and press ENTER.\r\n"
                                                 "Otherwise type \"\x1b[36mnew\x1b[32m\": ";
    // ENTPSW
    inline constexpr const char *kEnterPassword = "\x1b[0m\r\n"
                                                  "\x1b[1;32mEnter your password: ";
    // PSWNOG
    inline constexpr const char *kWrongPassword = "\x1b[0m\r\n"
                                                  "\r\n"
                                                  "\x1b[1;35mSorry, the password you have given is\r\n"
                                                  "incorrect.  Maybe you mistyped it?\r\n"
                                                  "\r\n"
                                                  "\x1b[32mEnter your password: ";
    // ALRDON
    inline constexpr const char *kAlreadyOnline = "\x1b[0m\r\n"
                                                  "\x1b[1;35mSorry, that User-ID is already in use\r\n"
                                                  "on the system at the moment.\r\n"
                                                  "\r\n"
                                                  "\x1b[32mIf you want to create another User-ID\r\n"
                                                  "for yourself, type \"\x1b[36mnew\x1b[32m\".  Otherwise\r\n"
                                                  "enter an alternate User-ID: ";
    // STRUKO
    inline constexpr const char *kThreeStrikes = "\x1b[0m\r\n"
                                                 "\r\n"
                                                 "\x1b[1;35mSorry, three strikes and you're out.\r\n"
                                                 "Please call back if you want to try\r\n"
                                                 "again.  Have a nice day...\r\n";
    // INTRO2
    inline constexpr const char *kNewcomer =
        "\x1b[0m\x1b[2J\x1b[0m\r\n"
        "\x1b[1;5;33mWelcome, newcomer!  \x1b[0;1;32mYou have logged on to the world's most\r\n"
        "advanced multi-user online system:  Worldgroup.\r\n"
        "\r\n"
        "Before going into that, though, let's get acquainted.  If\r\n"
        "you'll tell us a little bit about yourself, we'll create\r\n"
        "an account for you that you can use anytime for \"free\r\n"
        "samples\" of what we have to offer.  There will be certain\r\n"
        "things you won't be able to do (like posting messages, etc.)\r\n"
        "until you elect to become a full Member of the Board...\r\n"
        "but you will have a chance to see if you like us first.\r\n";
    // PREUID
    inline constexpr const char *kChooseUserId =
        "\x1b[0m\r\n"
        "\x1b[1;32mNow, you need to choose a \"User-ID\" for yourself.  Your User-ID will be your\r\n"
        "\"code name\" on this system.  You will use it to identify yourself to the\r\n"
        "system when you log on, and other users will know you by this name.  Your\r\n"
        "User-ID can be %d to %d characters long (including letters, spaces, commas,\r\n"
        "periods, and hyphens).  If you want it capitalized a certain way (for\r\n"
        "example, \"John McLean\"), type it in just that way.  If you use all lower\r\n"
        "case, or ALL UPPER CASE, the system will apply its own capitalization\r\n"
        "standards.\r\n"
        "\r\n"
        "\x1b[36mEnter the User-ID you want to be known as: \x1b[47m                             \x1b[40m\r\n"
        "\x1b[1A\x1b[43C\x1b[0;30;47m";
    // PREDID
    inline constexpr const char *kChooseUserIdDigits =
        "\x1b[0m\r\n"
        "\x1b[1;32mNow, you need to choose a \"User-ID\" for yourself.  Your User-ID will be your\r\n"
        "\"code name\" on this system.  You will use it to identify yourself to the\r\n"
        "system when you log on, and other users will know you by this name.  Your\r\n"
        "User-ID can be %d to %d letters long (including letters, spaces, commas,\r\n"
        "periods, hyphens, and digits).  If you want it capitalized a certain way\r\n"
        "(for example, \"John McLean\"), type it in just that way.  If you use all\r\n"
        "lower case, or ALL UPPER CASE, the system will apply its own capitalization\r\n"
        "standards.\r\n"
        "\r\n"
        "\x1b[36mEnter the User-ID you want to be known as: \x1b[47m                             \x1b[40m\r\n"
        "\x1b[1A\x1b[43C\x1b[0;30;47m";
    // GUSERID
    inline constexpr const char *kEnterUserIdAgain =
        "\x1b[0m\r\n"
        "\x1b[1;36mEnter the User-ID you want to use to identify yourself:\r\n"
        "\x1b[47m                             \x1b[40m\r\n"
        "\x1b[1A\x1b[0;30;47m";
    // UIDOK
    inline constexpr const char *kUserIdPreview =
        "\x1b[0m\r\n"
        "\x1b[1;32mHere is a simulated message, showing how your User-ID will appear to other\r\n"
        "users:\r\n"
        "\r\n"
        "   From \x1b[33m%s\x1b[32m: How does this run so many users at once?\r\n"
        "\r\n"
        "\x1b[36mAre you satisfied with your choice of User-ID (y/n)? \x1b[47m   \x1b[0m\r\n"
        "\x1b[1A\x1b[53C\x1b[30;47m";
    // PSWIRON
    inline constexpr const char *kChoosePassword =
        "\x1b[0m\r\n"
        "\x1b[1;32mOk, %s, now you'll also need to select a password, so that\r\n"
        "you can keep other people from using your account without your permission.\r\n"
        "Make it short and memorable, but not obvious.  The security of your account\r\n"
        "depends on nobody else knowing what your password is.";
    // GPSWORD1
    inline constexpr const char *kEnterNewPassword =
        "\x1b[0m\r\n"
        "\r\n"
        "\x1b[1;36mEnter the password you plan to use: \x1b[47m         \x1b[40m\r\n"
        "\x1b[1A\x1b[36C\x1b[0;30;47m";
    // GPSWORD2
    inline constexpr const char *kReenterPassword =
        "\x1b[0m\r\n"
        "\r\n"
        "\x1b[1;36mPlease reenter your password for verification: \x1b[47m         \x1b[40m\r\n"
        "\x1b[1A\x1b[47C\x1b[0;30;47m";
    // BADPSW1
    inline constexpr const char *kEasyPassword =
        "\x1b[0m\r\n"
        "\r\n"
        "\x1b[1;32mThe password you have chosen could easily be hacked by somebody\r\n"
        "wanting to steal your account.  Please choose something different\r\n"
        "for your safety. ";
    // BADPSW2
    inline constexpr const char *kPasswordsDiffer =
        "\x1b[0m\r\n"
        "\r\n"
        "\x1b[1;32mThe two password entries you have made do not match!  Please start\r\n"
        "again with your desired password. ";
    // PSWEPI3
    inline constexpr const char *kWriteItDown =
        "\x1b[0m\r\n"
        "\r\n"
        "\x1b[1;32mWRITE YOUR INFORMATION DOWN, if you haven't already.  There will be nothing\r\n"
        "anyone can do for you if you forget your User-ID or password.  We don't\r\n"
        "give out people's passwords by mail or over the phone, even if they \"sound\"\r\n"
        "totally honest.  So if you forget your password, or give it out to someone\r\n"
        "who shouldn't have it, you are \"up the creek\".  KEEP YOUR PASSWORD TO YOURSELF.\r\n"
        "\r\n"
        "\x1b[36mPress ENTER to create your account once you've written down your\r\n"
        "User-ID and password...";
    // NAAUID
    inline constexpr const char *kInvalidUserId =
        "\x1b[0m\r\n"
        "\x1b[1;35mSorry, that is not a valid User-ID for this system.  Try again...\r\n";
    // PL1UID
    inline constexpr const char *kUnavailableUserId =
        "\x1b[0m\r\n"
        "\x1b[1;35mSorry, that User-ID is not available at this time.  How about choosing\r\n"
        "something else instead?\r\n";
    // SMLUID2
    inline constexpr const char *kUserIdTooShort =
        "\x1b[0m\r\n"
        "\x1b[1;35mSorry, your User-ID must be at least %d characters long.  Try again...\r\n";
    // BIGUID
    inline constexpr const char *kUserIdTooLong =
        "\x1b[0;1;35m\r\n"
        "That's a little too long.  Maximum size for a User-ID is \x1b[36m%d \x1b[35mcharacters.\r\n";
    // UIDINU
    inline constexpr const char *kUserIdTaken =
        "\x1b[0m\r\n"
        "\x1b[1;35mSorry, someone else is already using \"%s\".  Try a different one...\r\n";
    // TOOBIG
    inline constexpr const char *kTooLong =
        "\x1b[0m\r\n"
        "\x1b[1;35mThat's a little too long.  A maximum of \x1b[36m%d \x1b[35mcharacters is allowed here.\r\n";
} // namespace wccmmud::host::text
