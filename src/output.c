#include "cli.h"

#include <stdio.h>

static void write_json_string(FILE *stream, const char *value) {
  const unsigned char *cursor = (const unsigned char *)value;
  fputc('"', stream);
  for (; *cursor != '\0'; cursor++) {
    switch (*cursor) {
      case '"': fputs("\\\"", stream); break;
      case '\\': fputs("\\\\", stream); break;
      case '\b': fputs("\\b", stream); break;
      case '\f': fputs("\\f", stream); break;
      case '\n': fputs("\\n", stream); break;
      case '\r': fputs("\\r", stream); break;
      case '\t': fputs("\\t", stream); break;
      default:
        if (*cursor < 0x20)
          fprintf(stream, "\\u%04x", *cursor);
        else
          fputc(*cursor, stream);
    }
  }
  fputc('"', stream);
}

void cli_print_command_list(cli_output_format format) {
  static const char *commands[] = {
      "list", "settings list [--values]", "settings get KEY",
      "settings set KEY VALUE",
      "wallpaper get OUTPUT", "wallpaper set OUTPUT ABS_PATH",
      "wallpaper clear OUTPUT",
  };

  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"commands\":[", stdout);
    for (size_t index = 0; index < sizeof(commands) / sizeof(commands[0]);
         index++) {
      if (index != 0) putchar(',');
      write_json_string(stdout, commands[index]);
    }
    fputs("]}\n", stdout);
    return;
  }

  puts("Available commands:");
  for (size_t index = 0; index < sizeof(commands) / sizeof(commands[0]);
       index++)
    printf("  %s\n", commands[index]);
}

void cli_print_setting_keys(cli_output_format format, const char *const *keys,
                            size_t count) {
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"settings\":[", stdout);
    for (size_t index = 0; index < count; index++) {
      if (index != 0) putchar(',');
      write_json_string(stdout, keys[index]);
    }
    fputs("]}\n", stdout);
    return;
  }

  puts("Supported settings:");
  for (size_t index = 0; index < count; index++)
    printf("  %s\n", keys[index]);
}

void cli_print_settings_values(cli_output_format format,
                               const char *const *keys,
                               const char *const *values, size_t count) {
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"settings\":[", stdout);
    for (size_t index = 0; index < count; index++) {
      if (index != 0) putchar(',');
      fputs("{\"key\":", stdout);
      write_json_string(stdout, keys[index]);
      fputs(",\"value\":", stdout);
      write_json_string(stdout, values[index]);
      putchar('}');
    }
    fputs("]}\n", stdout);
    return;
  }

  for (size_t index = 0; index < count; index++)
    printf("%s: %s\n", keys[index],
           values[index][0] == '\0' ? "<unset>" : values[index]);
}

void cli_print_setting(cli_output_format format, const char *key,
                       const char *value, bool updated) {
  if (format == CLI_OUTPUT_JSON) {
    printf("{\"schema_version\":1,\"setting\":");
    write_json_string(stdout, key);
    fputs(",\"value\":", stdout);
    write_json_string(stdout, value);
    printf(",\"updated\":%s}\n", updated ? "true" : "false");
    return;
  }

  if (updated)
    printf("Updated %s: %s\n", key, value[0] == '\0' ? "<unset>" : value);
  else
    printf("%s: %s\n", key, value[0] == '\0' ? "<unset>" : value);
}

void cli_print_wallpaper(cli_output_format format, const char *output_name,
                         const char *path, bool updated) {
  if (format == CLI_OUTPUT_JSON) {
    printf("{\"schema_version\":1,\"output\":");
    write_json_string(stdout, output_name);
    fputs(",\"wallpaper\":", stdout);
    write_json_string(stdout, path);
    printf(",\"updated\":%s}\n", updated ? "true" : "false");
    return;
  }

  printf("%s wallpaper for %s: %s\n", updated ? "Updated" : "Wallpaper",
         output_name, path[0] == '\0' ? "<unset>" : path);
}

int cli_print_error(cli_output_format format, int exit_code, const char *code,
                    const char *message) {
  if (format == CLI_OUTPUT_JSON) {
    fprintf(stderr, "{\"schema_version\":1,\"error\":{\"code\":");
    write_json_string(stderr, code);
    fputs(",\"message\":", stderr);
    write_json_string(stderr, message);
    fputs("}}\n", stderr);
  } else {
    fprintf(stderr, "plainroot-ctl: %s\n", message);
  }
  return exit_code;
}
