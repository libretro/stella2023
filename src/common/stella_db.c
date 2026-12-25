/*============================================================================
//
//   SSSS    tt          lll  lll
//  SS  SS   tt           ll   ll
//  SS     tttttt  eeee   ll   ll   aaaa
//   SSSS    tt   ee  ee  ll   ll      aa
//      SS   tt   eeeeee  ll   ll   aaaaa  --  "An Atari 2600 VCS Emulator"
//  SS  SS   tt   ee      ll   ll  aa  aa
//   SSSS     ttt  eeeee llll llll  aaaaa
//
// Copyright (c) 1995-2024 by Bradford W. Mott, Stephen Anthony
// and the Stella Team
//
// See the file "License.txt" for information on usage and redistribution of
// this file, and for a DISCLAIMER OF ALL WARRANTIES.
//==========================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sqlite3.h>

#include "file_lend.h"
#include "json_text.h"
#include "logger.h"
#include "properties.h"
#include "settings.h"
#include "stella_db.h"
#ifdef BSPF_MACOS
#include "settings_macos.h"
#endif

#define CURRENT_VERSION 1

#ifdef BSPF_WINDOWS
#define LEGACY_SETTINGS_FILE "stella.ini"
#else
#define LEGACY_SETTINGS_FILE "stellarc"
#endif

enum statement
{
   SETTINGS_SAVE = 0,
   SETTINGS_LOAD,
   PROPERTIES_SAVE,
   PROPERTIES_LOAD,
   PROPERTIES_REMOVE,
   SCORES_SAVE,
   SCORES_LOAD,
   NUM_STATEMENTS
};

static const char *const statements[NUM_STATEMENTS] = {
   "INSERT OR REPLACE INTO `settings` VALUES (?, ?)",
   "SELECT `setting`, `value` FROM `settings`",
   "INSERT OR REPLACE INTO `properties` VALUES (?, ?)",
   "SELECT `properties` FROM `properties` WHERE `md5` = ?",
   "DELETE FROM `properties` WHERE `md5` = ?",
   "INSERT OR REPLACE INTO `highscores` VALUES (?, ?, ?)",
   "SELECT `highscore_data` FROM `highscores` WHERE `md5` = ? AND `variation` = ?"
};

static const char create_tables[] =
   "CREATE TABLE IF NOT EXISTS `settings` (`setting` TEXT PRIMARY KEY, `value` TEXT)"
   " WITHOUT ROWID;"
   "CREATE TABLE IF NOT EXISTS `properties` (`md5` TEXT PRIMARY KEY, `properties` TEXT)"
   " WITHOUT ROWID;"
   "CREATE TABLE IF NOT EXISTS `highscores` (`md5` TEXT, `variation` TEXT,"
   " `highscore_data` TEXT, PRIMARY KEY (`md5`, `variation`)) WITHOUT ROWID;";

typedef struct stella_db
{
   store_t store;
   sqlite3 *handle;
   sqlite3_stmt *statement[NUM_STATEMENTS];
   char *path;
   char *directory;       /* the start of 'path' */
} stella_db_t;

static void log_with(enum logger_level level, const char *what, const char *more)
{
   char text[1024];

   sprintf(text, "%.500s%.500s", what, more);
   logger_log(text, level);
}

/* False, for the convenience of the caller */
static bool failed(const stella_db_t *db)
{
   logger_error(sqlite3_errmsg(db->handle));
   return false;
}

static bool execute(const stella_db_t *db, const char *sql)
{
   return sqlite3_exec(db->handle, sql, NULL, NULL, NULL) == SQLITE_OK || failed(db);
}

/* The statement with up to three texts for it, which are lent until it is
   finished. NULL if that isn't possible. */
static sqlite3_stmt *begin(stella_db_t *db, enum statement which, const char *first,
                           const char *second, const char *third)
{
   int i;
   const char *texts[3];
   sqlite3_stmt *statement = db->statement[which];

   texts[0] = first;
   texts[1] = second;
   texts[2] = third;

   for (i = 0; i < 3 && texts[i]; i++)
      if (sqlite3_bind_text(statement, i + 1, texts[i], -1, SQLITE_STATIC) != SQLITE_OK)
      {
         failed(db);
         return NULL;
      }
   return statement;
}

static void finish(sqlite3_stmt *statement)
{
   sqlite3_reset(statement);
   sqlite3_clear_bindings(statement);
}

/* A statement that has no result */
static bool run(stella_db_t *db, enum statement which, const char *first,
                const char *second, const char *third)
{
   bool ok;
   sqlite3_stmt *statement = begin(db, which, first, second, third);

   if (!statement)
      return false;
   ok = sqlite3_step(statement) == SQLITE_DONE || failed(db);
   finish(statement);
   return ok;
}

/* The first column as text, or NULL. The caller has to finish the statement. */
static const char *fetch(stella_db_t *db, sqlite3_stmt *statement)
{
   const int result = sqlite3_step(statement);

   if (result == SQLITE_ROW)
      return (const char*)sqlite3_column_text(statement, 0);
   if (result != SQLITE_DONE)
      failed(db);
   return NULL;
}

/* Settings */

static void load_settings(void *data, settings_t *settings)
{
   const char *key;
   stella_db_t *db         = (stella_db_t*)data;
   sqlite3_stmt *statement = db->statement[SETTINGS_LOAD];

   while ((key = fetch(db, statement)))
   {
      const char *value = (const char*)sqlite3_column_text(statement, 1);

      settings_put(settings, key, value ? value : "");
   }
   finish(statement);
}

static bool save_setting(void *data, const char *key, const char *value)
{
   return run((stella_db_t*)data, SETTINGS_SAVE, key, value, NULL);
}

static bool save_settings(void *data, const settings_t *settings)
{
   size_t i;
   stella_db_t *db = (stella_db_t*)data;
   bool ok         = execute(db, "BEGIN TRANSACTION");

   for (i = 0; i < settings->count && ok; i++)
      if (settings->entries[i].permanent)
         ok = save_setting(db, settings->entries[i].key, settings->entries[i].value);

   if (ok && execute(db, "COMMIT TRANSACTION"))
      return true;
   /* Harmless if there is no transaction */
   sqlite3_exec(db->handle, "ROLLBACK TRANSACTION", NULL, NULL, NULL);
   return false;
}

/* Properties, as a JSON object */

typedef struct text_buffer
{
   char *text;
   size_t length;
   size_t capacity;
} text_buffer_t;

/* Leaves room for the terminator */
static int append(const void *buf, int len, void *user)
{
   text_buffer_t *buffer = (text_buffer_t*)user;

   if (buffer->length + len >= buffer->capacity)
   {
      const size_t capacity = (buffer->length + len) * 2 + 256;
      char *text            = (char*)realloc(buffer->text, capacity);

      if (!text)
         return 0;
      buffer->text     = text;
      buffer->capacity = capacity;
   }
   memcpy(buffer->text + buffer->length, buf, len);
   buffer->length              += len;
   buffer->text[buffer->length] = '\0';
   return len;
}

/* The text of a string, and any other value as compact JSON */
static bool read_value(text_buffer_t *buffer, const rjson_span_t *value)
{
   struct json_writer writer;

   buffer->length = 0;
   if (value->type == RJSON_STRING)
   {
      size_t length;

      if (value->length + 1 > buffer->capacity)
      {
         char *text = (char*)realloc(buffer->text, value->length + 1);

         if (!text)
            return false;
         buffer->text     = text;
         buffer->capacity = value->length + 1;
      }
      return json_get_string(value, buffer->text, &length) != 0;
   }

   if (!json_write_start(&writer, append, buffer, 0))
      return false;
   json_write_value(&writer, value);
   return json_write_finish(&writer) && buffer->text;
}

static void read_properties(properties_t *properties, const char *text)
{
   text_buffer_t buffer;
   rjson_span_t root, name, value;
   struct json_walk members;

   if (!json_read(text, strlen(text), &root) || root.type != RJSON_OBJECT)
   {
      logger_error("the saved properties of this ROM can't be read");
      return;
   }

   memset(&buffer, 0, sizeof(buffer));
   json_walk_start(&members, &root);
   while (json_walk_next(&members, &name, &value))
   {
      int prop;

      for (prop = 0; prop < PROP_COUNT; prop++)
         if (json_equal(&name, property_name((enum property)prop)))
            break;
      if (prop < PROP_COUNT && read_value(&buffer, &value))
         properties_set(properties, (enum property)prop, buffer.text);
   }
   free(buffer.text);
}

static bool load_properties(void *data, const char *md5, properties_t *properties)
{
   const char *text;
   stella_db_t *db         = (stella_db_t*)data;
   sqlite3_stmt *statement = begin(db, PROPERTIES_LOAD, md5, NULL, NULL);

   if (!statement)
      return false;
   properties_clear(properties);
   if ((text = fetch(db, statement)))
      read_properties(properties, text);
   finish(statement);
   return text != NULL;
}

static bool save_properties(void *data, const properties_t *properties)
{
   int prop;
   bool ok;
   struct json_writer writer;
   text_buffer_t buffer;

   memset(&buffer, 0, sizeof(buffer));
   if (!json_write_start(&writer, append, &buffer, 2))
      return false;

   json_write_open(&writer, '{');
   for (prop = 0; prop < PROP_COUNT; prop++)
   {
      rjson_span_t parsed;
      const char *name   = property_name((enum property)prop);
      const char *value  = properties_get(properties, prop);
      const size_t length = strlen(value);

      if (!strcmp(value, property_default((enum property)prop)))
         continue;

      json_write_name(&writer, name, strlen(name));
      if (json_read(value, length, &parsed))
         json_write_value(&writer, &parsed);
      else
         json_write_string(&writer, value, length);
   }
   json_write_close(&writer, '}');

   ok = json_write_finish(&writer) && buffer.text &&
      run((stella_db_t*)data, PROPERTIES_SAVE,
            properties_get(properties, PROP_CART_MD5), buffer.text, NULL);
   free(buffer.text);
   return ok;
}

static void remove_properties(void *data, const char *md5)
{
   run((stella_db_t*)data, PROPERTIES_REMOVE, md5, NULL, NULL);
}

/* High scores */

static char *load_scores(void *data, const char *md5, int variation)
{
   char number[SETTINGS_NUMBER_SIZE];
   const char *text;
   sqlite3_stmt *statement;
   char *copy      = NULL;
   stella_db_t *db = (stella_db_t*)data;

   sprintf(number, "%d", variation);
   if (!(statement = begin(db, SCORES_LOAD, md5, number, NULL)))
      return NULL;
   if ((text = fetch(db, statement)))
   {
      const size_t size = strlen(text) + 1;

      if ((copy = (char*)malloc(size)))
         memcpy(copy, text, size);
   }
   finish(statement);
   return copy;
}

static bool save_scores(void *data, const char *md5, int variation, const char *text)
{
   char number[SETTINGS_NUMBER_SIZE];

   sprintf(number, "%d", variation);
   return run((stella_db_t*)data, SCORES_SAVE, md5, number, text);
}

/* What older versions have left */

/* To be freed */
static char *path_of(const stella_db_t *db, const char *name)
{
   char *path = (char*)malloc(strlen(db->directory) + strlen(name) + 1);

   if (path)
   {
      strcpy(path, db->directory);
      strcat(path, name);
   }
   return path;
}

/* Without the blanks around it, and without any tabs */
static char *trim(char *text)
{
   char *in;
   char *out = text;

   for (in = text; *in; in++)
      if (*in != '\t')
         *out++ = *in;
   while (out > text && strchr(" \r\n\v\f", out[-1]))
      out--;
   *out = '\0';
   while (*text && strchr(" \r\n\v\f", *text))
      text++;
   return text;
}

/* Lines of 'key = value', and comments after a semicolon */
static void import_config_file(stella_db_t *db, const struct file_lend *file)
{
   char *line;
   char *text = (char*)malloc(file->size + 1);

   if (!text)
      return;
   memcpy(text, file->data, file->size);
   text[file->size] = '\0';

   for (line = text; line; )
   {
      char *value;
      char *next = strchr(line, '\n');

      if (next)
         *next++ = '\0';
      if (line[strspn(line, "\t")] != ';' && (value = strchr(line, '=')))
      {
         const char *key;

         *value++ = '\0';
         key      = trim(line);
         if (key[0])
            save_setting(db, key, trim(value));
      }
      line = next;
   }
   free(text);
}

static void import_properties(stella_db_t *db, const struct file_lend *file)
{
   properties_t properties;
   const char *text = (const char*)file->data;
   const char *end  = text + file->size;

   properties_init(&properties);
   while (properties_read(&properties, &text, end))
      if (properties_get(&properties, PROP_CART_MD5)[0])
         save_properties(db, &properties);
   properties_free(&properties);
}

/* False if there is no such file */
static bool import_file(stella_db_t *db, const char *name,
                        void (*import)(stella_db_t *db, const struct file_lend *file))
{
   bool ok;
   struct file_lend file;
   char *path = path_of(db, name);

   if (!path)
      return false;
   if ((ok = file_lend_open(&file, path) != 0))
   {
      log_with(LOGGER_INFO, "importing ", path);
      if (execute(db, "BEGIN TRANSACTION"))
      {
         import(db, &file);
         execute(db, "COMMIT TRANSACTION");
      }
      file_lend_close(&file);
   }
   free(path);
   return ok;
}

#ifdef BSPF_MACOS
static void import_setting(void *data, const char *key, const char *value)
{
   save_setting(data, key, value);
}
#else
/* It used to be a database of its own. False if there is none. */
static bool import_old_settings(stella_db_t *db)
{
   struct file_lend file;
   sqlite3_stmt *attach;
   bool ok    = false;
   char *path = path_of(db, "settings.sqlite3");

   if (path && file_lend_open(&file, path))
   {
      file_lend_close(&file);
      ok = true;
      log_with(LOGGER_INFO, "importing ", path);

      if (sqlite3_prepare_v2(db->handle, "ATTACH DATABASE ? AS `old_db`", -1, &attach, NULL)
            == SQLITE_OK)
      {
         sqlite3_bind_text(attach, 1, path, -1, SQLITE_STATIC);
         if (sqlite3_step(attach) == SQLITE_DONE)
         {
            sqlite3_reset(attach);
            execute(db, "INSERT INTO `settings` SELECT * FROM `old_db`.`settings`");
            execute(db, "DETACH DATABASE `old_db`");
         }
         else
            failed(db);
         sqlite3_finalize(attach);
      }
      else
         failed(db);
   }
   free(path);
   return ok;
}
#endif

static bool import_all(stella_db_t *db)
{
#ifdef BSPF_MACOS
   settings_macos_read(import_setting, db);
#else
   if (!import_old_settings(db))
      import_file(db, LEGACY_SETTINGS_FILE, import_config_file);
#endif
   import_file(db, "stella.pro", import_properties);
   return execute(db, "PRAGMA user_version = 1");
}

/* Opening */

static void close_db(void *data)
{
   int i;
   stella_db_t *db = (stella_db_t*)data;

   for (i = 0; i < NUM_STATEMENTS; i++)
      sqlite3_finalize(db->statement[i]);
   sqlite3_close_v2(db->handle);
   free(db->path);
   free(db->directory);
   free(db);
}

static bool open_file(stella_db_t *db)
{
   return sqlite3_open(db->path, &db->handle) == SQLITE_OK &&
      sqlite3_exec(db->handle, "PRAGMA schema_version", NULL, NULL, NULL) == SQLITE_OK;
}

static int user_version(const stella_db_t *db)
{
   sqlite3_stmt *statement;
   int version = -1;

   if (sqlite3_prepare_v2(db->handle, "PRAGMA user_version", -1, &statement, NULL)
         != SQLITE_OK)
      return -1;
   if (sqlite3_step(statement) == SQLITE_ROW)
      version = sqlite3_column_int(statement, 0);
   sqlite3_finalize(statement);
   return version;
}

static bool open_db(stella_db_t *db)
{
   int i;

   if (!open_file(db))
   {
      log_with(LOGGER_INFO, "the database seems to be corrupt, starting a new one: ", db->path);
      sqlite3_close_v2(db->handle);
      db->handle = NULL;
      remove(db->path);
      if (!open_file(db))
         return failed(db);
   }

   if (!execute(db, "PRAGMA journal_mode=WAL") || !execute(db, "PRAGMA synchronous=1"))
      return false;
   i = sqlite3_wal_checkpoint_v2(db->handle, NULL, SQLITE_CHECKPOINT_TRUNCATE, NULL, NULL);
   if (i != SQLITE_OK && i != SQLITE_BUSY)
      log_with(LOGGER_ERROR, "failed to checkpoint the WAL of ", db->path);

   if (!execute(db, create_tables))
      return false;
   for (i = 0; i < NUM_STATEMENTS; i++)
      if (sqlite3_prepare_v2(db->handle, statements[i], -1, &db->statement[i], NULL)
            != SQLITE_OK)
         return failed(db);

   switch (user_version(db))
   {
      case 0:
         return import_all(db);
      case CURRENT_VERSION:
         return true;
      default:
         logger_error("the database is from another version of Stella");
         return false;
   }
}

store_t *stella_db_open(const char *directory)
{
   stella_db_t *db = (stella_db_t*)calloc(1, sizeof(*db));

   if (!db)
      return NULL;

   if ((db->directory = (char*)malloc(strlen(directory) + 1)))
   {
      strcpy(db->directory, directory);
      db->path = path_of(db, "stella.sqlite3");
   }
   if (!db->path || !open_db(db))
   {
      log_with(LOGGER_ERROR, "settings and scores can't be kept in ", directory);
      close_db(db);
      return NULL;
   }

   db->store.data              = db;
   db->store.load_settings     = load_settings;
   db->store.save_settings     = save_settings;
   db->store.save_setting      = save_setting;
   db->store.load_properties   = load_properties;
   db->store.save_properties   = save_properties;
   db->store.remove_properties = remove_properties;
   db->store.load_scores       = load_scores;
   db->store.save_scores       = save_scores;
   db->store.close             = close_db;
   return &db->store;
}

const char *stella_db_path(const store_t *store)
{
   return ((const stella_db_t*)store->data)->path;
}
