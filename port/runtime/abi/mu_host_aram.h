/* ARAM the native hosts back (MuHostApi::aram_size). The game sizes its animation heap (AllA)
 * from it. Squad Strike builds give 64 MiB: AllA keeps the size it had at 40 MiB (it holds four
 * fighters a side, MU_SQUAD_ONLINE_ALLA in mu_squad_wire.h; mu_squad_animation_heap stops it at
 * 40 MiB), and the ARAM heap above it grows from 3 MiB to 27 MiB. That heap takes a fighter's
 * animation file the preloader did not place (ftData_80085A14): two Akaneia fighters online
 * (Shadow's is 1.9 MB) overflowed 3 MiB and stopped the game at lbmemory.c:168 (1.0.64 reports). Every other build keeps 32 MiB, byte-identical. On YouGame a squad
 * build never meets a plain one: its online keys carry "sq" (yougame_squad.h) and its Friends console
 * key ends in "-sq" (yougame_link.cpp console_io), so the two sides share this value. A Slippi peer
 * can have the other value; ARAM is outside the rollback snapshots.
 * Kept out of mu_host.h, which is the ABI table and carries no build switches.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MU_HOST_ARAM_H
#define MU_HOST_ARAM_H

#ifndef MU_HOST_ARAM_BYTES
#if defined(MU_SQUAD) && MU_SQUAD
#define MU_HOST_ARAM_BYTES 0x04000000u
#else
#define MU_HOST_ARAM_BYTES 0x02000000u
#endif
#endif

#endif
