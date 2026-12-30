#pragma once

#include "dfhack_shared.h"

struct Config
{
    Config();
    void load(color_ostream & out);
    void save(color_ostream & out);
    template<typename T>
    void set(color_ostream & out, T & saved, const T & value)
    {
        if (saved == value)
        {
            return;
        }
        saved = value;
        save(out);
    }
    template<typename T>
    void set(color_ostream & out, volatile T & saved, const T & value)
    {
        set(out, saved, (const volatile T &)value);
    }

    bool write_console;
    bool write_log;
    bool record_movie;
    bool no_quit;
    bool camera;
    bool military;
    bool trade;
    bool fps_meter;
    std::string manage_labors;
    bool manage_nobles;
    uint8_t cancel_announce;
    bool allow_pause;
};

extern Config config;
