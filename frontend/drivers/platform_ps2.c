/* RetroArch - A frontend for libretro.
 * Copyright (C) 2010-2018 - Francisco Javier Trujillo Mata - fjtrujy
 *
 * RetroArch is free software: you can redistribute it and/or modify it under the terms
 * of the GNU General Public License as published by the Free Software Found-
 * ation, either version 3 of the License, or (at your option) any later version.
 *
 * RetroArch is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
 * without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 * PURPOSE. See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with RetroArch.
 * If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <sbv_patches.h>
#include <sifrpc.h>
#include <iopcontrol.h>
#include <elf-loader.h>
#include <ps2_all_drivers.h>
#include <libpwroff.h>
#include <ps2sdkapi.h>

#include <file/file_path.h>
#include <string/stdstring.h>

#include "../frontend_driver.h"
#include "../../defaults.h"
#include "../../file_path_special.h"
#include "../../paths.h"
#include "../../retroarch.h"
#include "../../verbosity.h"

#ifdef HAVE_CDVD
#include <libcdvd.h>
#endif

static enum frontend_fork ps2_fork_mode = FRONTEND_FORK_NONE;

static void frontend_ps2_get_env(int *argc, char *argv[],
      void *args, void *params_data)
{
   unsigned i;
   struct rarch_main_wrap *params = (struct rarch_main_wrap*)params_data;
   char *root_path                = NULL;

   if (*argc > 1 && !string_is_empty(argv[1]))
   {
      params->content_path = argv[1];
      params->touched      = true;
   }
   else
   {
      static char auto_rom[256] = "cdrom0:\\CPS2\\ROMS\\csclub.zip;1";
      FILE *fp = fopen("cdrom0:\\CPS2\\ROM.TXT;1", "r");
      if (fp)
      {
         if (fgets(auto_rom, sizeof(auto_rom), fp))
            auto_rom[strcspn(auto_rom, "\r\n")] = 0;
         fclose(fp);
      }
      params->content_path = auto_rom;
      params->touched      = true;
   }

   if (!string_is_empty(argv[0]))
   {
      char *slash = strrchr(argv[0], '/');
      if (!slash)
         slash = strrchr(argv[0], '\\');
      if (!slash)
         slash = strrchr(argv[0], ':');
      if (slash)
      {
         size_t len = (slash - argv[0]) + 1;
         root_path  = (char*)malloc(len + 1);
         if (root_path)
         {
            memcpy(root_path, argv[0], len);
            root_path[len] = '\0';
         }
      }
   }

   if (string_is_empty(root_path))
      root_path = strdup("mc0:/RETROARCH/");

   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_CORE], root_path,
         "CORES", sizeof(g_defaults.dirs[DEFAULT_DIR_CORE]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_CORE_INFO], root_path,
         "INFO", sizeof(g_defaults.dirs[DEFAULT_DIR_CORE_INFO]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_ASSETS], root_path,
         "ASSETS", sizeof(g_defaults.dirs[DEFAULT_DIR_ASSETS]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_DATABASE], root_path,
         "DATABASE/RDB", sizeof(g_defaults.dirs[DEFAULT_DIR_DATABASE]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_CHEATS], root_path,
         "CHEATS", sizeof(g_defaults.dirs[DEFAULT_DIR_CHEATS]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_MENU_CONFIG], root_path,
         "CONFIG", sizeof(g_defaults.dirs[DEFAULT_DIR_MENU_CONFIG]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_CORE_ASSETS], root_path,
         "DOWNLOADS", sizeof(g_defaults.dirs[DEFAULT_DIR_CORE_ASSETS]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_PLAYLIST], root_path,
         "PLAYLISTS", sizeof(g_defaults.dirs[DEFAULT_DIR_PLAYLIST]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_RECORD_CONFIG], root_path,
         "RECORDS_CONFIG", sizeof(g_defaults.dirs[DEFAULT_DIR_RECORD_CONFIG]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_RECORD_OUTPUT], root_path,
         "RECORDS", sizeof(g_defaults.dirs[DEFAULT_DIR_RECORD_OUTPUT]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_REMAP], root_path,
         "CONFIG/REMAPS", sizeof(g_defaults.dirs[DEFAULT_DIR_REMAP]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_SCREENSHOT], root_path,
         "SCREENSHOTS", sizeof(g_defaults.dirs[DEFAULT_DIR_SCREENSHOT]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_SRAM], root_path,
         "SAVEFILES", sizeof(g_defaults.dirs[DEFAULT_DIR_SRAM]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_SAVESTATE], root_path,
         "SAVESTATES", sizeof(g_defaults.dirs[DEFAULT_DIR_SAVESTATE]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_SYSTEM], root_path,
         "SYSTEM", sizeof(g_defaults.dirs[DEFAULT_DIR_SYSTEM]));
   fill_pathname_join(g_defaults.dirs[DEFAULT_DIR_LOGS], root_path,
         "LOGS", sizeof(g_defaults.dirs[DEFAULT_DIR_LOGS]));

#ifndef IS_SALAMANDER
   fill_pathname_join(g_defaults.path_config, root_path,
         FILE_PATH_MAIN_CONFIG, sizeof(g_defaults.path_config));
#endif

   for (i = 0; i < DEFAULT_DIR_LAST; i++)
   {
      const char *dir_path = g_defaults.dirs[i];
      if (!string_is_empty(dir_path))
         path_mkdir(dir_path);
   }

   if (root_path)
      free(root_path);
}

static void frontend_ps2_init(void *data)
{
   (void)data;

   SifInitRpc(0);
#if !defined(DEBUG) || defined(BUILD_FOR_PCSX2)
   while (!SifIopReset("", 0)) { }
#endif
   while (!SifIopSync()) { }

   SifInitRpc(0);
   sbv_patch_enable_lmb();
   sbv_patch_disable_prefix_check();

   init_fileXio_driver();
   init_memcard_driver(true);
   init_usb_driver(true);
   init_cdfs_driver();
   init_audio_driver();
   init_joystick_driver(true);
   init_poweroff_driver();

#ifdef HAVE_CDVD
   sceCdInit(SCECdINoD);
#endif
}

static void frontend_ps2_deinit(void *data)
{
   (void)data;

   deinit_joystick_driver(true);
   deinit_audio_driver();
   deinit_cdfs_driver();
   deinit_usb_driver(true);
   deinit_memcard_driver(true);
   deinit_fileXio_driver();
   deinit_poweroff_driver();
}

static void frontend_ps2_exec(const char *path, bool should_load_game)
{
   char *argp[2] = { NULL, NULL };
   int args      = 0;

   RARCH_LOG("Attempt to load executable: [%s].\n", path);

   if (string_is_empty(path))
      return;

   argp[args++] = (char*)path;

   if (should_load_game && !path_is_empty(RARCH_PATH_CONTENT))
      argp[args++] = (char*)path_get(RARCH_PATH_CONTENT);

   frontend_ps2_deinit(NULL);
   LoadExecPS2(path, args, argp);
}

static bool frontend_ps2_set_fork(enum frontend_fork fork_mode)
{
   switch (fork_mode)
   {
      case FRONTEND_FORK_CORE:
         ps2_fork_mode = fork_mode;
         break;
      case FRONTEND_FORK_CORE_WITH_ARGS:
         ps2_fork_mode = fork_mode;
         break;
      case FRONTEND_FORK_RESTART:
         ps2_fork_mode = FRONTEND_FORK_CORE;
         {
            char executable_path[FILENAME_MAX];
            fill_pathname_join(executable_path, g_defaults.dirs[DEFAULT_DIR_CORE],
                  SALAMANDER_FILE, sizeof(executable_path));
            frontend_ps2_exec(executable_path, false);
         }
         break;
      case FRONTEND_FORK_NONE:
      default:
         return false;
   }

   return true;
}

static void frontend_ps2_exitspawn(char *s, size_t len, char *args)
{
   bool should_load_game = false;

   if (ps2_fork_mode == FRONTEND_FORK_NONE)
      return;

   switch (ps2_fork_mode)
   {
      case FRONTEND_FORK_CORE_WITH_ARGS:
         should_load_game = true;
         break;
      case FRONTEND_FORK_NONE:
      default:
         break;
   }

   frontend_ps2_exec(s, should_load_game);
}

static void frontend_ps2_shutdown(bool unused)
{
   (void)unused;
   poweroffShutdown();
}

static int frontend_ps2_get_rating(void)
{
   return 10;
}

enum frontend_architecture frontend_ps2_get_arch(void)
{
   return FRONTEND_ARCH_MIPS;
}

static int frontend_ps2_parse_drive_list(void *data, bool load_content)
{
   file_list_t *list = (file_list_t*)data;
   enum msg_hash_enums enum_idx = load_content ?
      MENU_ENUM_LABEL_FILE_DETECT_CORE_LIST_PUSH_DIR :
      MENU_ENUM_LABEL_FILE_BROWSER_DIRECTORY;

   menu_entries_append(list,
         "mc0:/",
         msg_hash_to_str(MENU_ENUM_LABEL_FILE_BROWSER_DIRECTORY),
         enum_idx,
         FILE_TYPE_DIRECTORY, 0, 0, NULL);
   menu_entries_append(list,
         "mc1:/",
         msg_hash_to_str(MENU_ENUM_LABEL_FILE_BROWSER_DIRECTORY),
         enum_idx,
         FILE_TYPE_DIRECTORY, 0, 0, NULL);
   menu_entries_append(list,
         "mass:/",
         msg_hash_to_str(MENU_ENUM_LABEL_FILE_BROWSER_DIRECTORY),
         enum_idx,
         FILE_TYPE_DIRECTORY, 0, 0, NULL);
   menu_entries_append(list,
         "cdrom0:/",
         msg_hash_to_str(MENU_ENUM_LABEL_FILE_BROWSER_DIRECTORY),
         enum_idx,
         FILE_TYPE_DIRECTORY, 0, 0, NULL);
   menu_entries_append(list,
         "host:/",
         msg_hash_to_str(MENU_ENUM_LABEL_FILE_BROWSER_DIRECTORY),
         enum_idx,
         FILE_TYPE_DIRECTORY, 0, 0, NULL);

   return 0;
}

frontend_ctx_driver_t frontend_ctx_ps2 = {
   frontend_ps2_get_env,         /* get_env */
   frontend_ps2_init,            /* init */
   frontend_ps2_deinit,          /* deinit */
   frontend_ps2_exitspawn,       /* exitspawn */
   NULL,                         /* process_args */
   frontend_ps2_exec,            /* exec */
   frontend_ps2_set_fork,        /* set_fork */
   frontend_ps2_shutdown,        /* shutdown */
   NULL,                         /* get_name */
   NULL,                         /* get_os */
   frontend_ps2_get_rating,      /* get_rating */
   NULL,                         /* load_content */
   frontend_ps2_get_arch,        /* get_architecture */
   NULL,                         /* get_powerstate */
   frontend_ps2_parse_drive_list,/* parse_drive_list */
   NULL,                         /* get_mem_total */
   NULL,                         /* get_mem_free */
   NULL,                         /* install_signal_handler */
   NULL,                         /* get_sighandler_state */
   NULL,                         /* set_sighandler_state */
   NULL,                         /* destroy_sighandler_state */
   NULL,                         /* attach_console */
   NULL,                         /* detach_console */
   NULL,                         /* get_lakka_version */
   NULL,                         /* set_screen_brightness */
   NULL,                         /* watch_path_for_changes */
   NULL,                         /* check_for_path_changes */
   NULL,                         /* set_sustained_performance_mode */
   NULL,                         /* get_cpu_model_name */
   NULL,                         /* get_user_language */
   NULL,                         /* is_narrator_running */
   "ps2",                        /* ident */
   NULL                          /* get_video_driver */
};
