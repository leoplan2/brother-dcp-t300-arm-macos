#define _POSIX_C_SOURCE 200809L

#include <cups/sidechannel.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static const unsigned char padding[4096] = {0};
static const char uel[] = "\x1b%-12345X";

enum printer_command {
    PRINT_NOZZLE_CHECK = 1,
    CLEAN_HEADS,
    REPORT_LEVELS,
};

enum ink_channel {
    INK_BLACK,
    INK_CYAN,
    INK_MAGENTA,
    INK_YELLOW,
    INK_COUNT,
};

static int write_command(FILE *output, const char *command)
{
    return fwrite(padding, 1, sizeof(padding), output) == sizeof(padding) &&
           fprintf(output, "%s@PJL EXECUTE %s\r\n%s", uel, command, uel) >= 0;
}

static void parse_level(const char *line, int levels[INK_COUNT])
{
    unsigned channel, amount, capacity;
    int end = 0;
    if (sscanf(line, "INFOMAINTE=\"A%1u,%*8u,%*8u,%8x,%8x\"%n",
               &channel, &amount, &capacity, &end) != 3 ||
        !end || channel < 1 || channel > INK_COUNT || !capacity ||
        amount > capacity) {
        return;
    }

    // Match the ink-level buckets reported by the Intel filter.
    static const int buckets[] = {10, 25, 40, 55, 70, 85, 100};
    int level = 0;
    if (amount) {
        level = 100;
        for (size_t i = 0; i < sizeof(buckets) / sizeof(buckets[0]); ++i) {
            if ((uint64_t)amount * 100 < (uint64_t)capacity * buckets[i]) {
                level = buckets[i];
                break;
            }
        }
    }
    levels[channel - 1] = level;
}

static double monotonic_seconds(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return 0;
    }
    return now.tv_sec + now.tv_nsec / 1000000000.0;
}

static size_t read_levels(int levels[INK_COUNT])
{
    char input[1024], line[128];
    size_t used = 0;
    size_t received = 0;
    int oversized = 0;
    double start = monotonic_seconds();
    if (!start) {
        return 0;
    }
    double remaining = 7;
    while (remaining > 0) {
        ssize_t count = cupsBackChannelRead(input, sizeof(input), remaining);
        if (count <= 0) {
            break;
        }
        received += (size_t)count;
        for (ssize_t i = 0; i < count; ++i) {
            char byte = input[i];
            if (byte == '\r' || byte == '\n' || byte == '\f') {
                if (used && !oversized) {
                    line[used] = '\0';
                    parse_level(line, levels);
                }
                used = 0;
                oversized = 0;
            } else if (!oversized && used < sizeof(line) - 1) {
                line[used++] = byte;
            } else {
                oversized = 1;
            }
        }
        if (levels[INK_BLACK] >= 0 && levels[INK_CYAN] >= 0 &&
            levels[INK_MAGENTA] >= 0 && levels[INK_YELLOW] >= 0) {
            break;
        }
        remaining = 7 - (monotonic_seconds() - start);
    }
    if (used && !oversized) {
        line[used] = '\0';
        parse_level(line, levels);
    }
    return received;
}

static int set_ink_notifications(FILE *output, int enabled)
{
    const char *state = enabled ? "ON" : "OFF";
    return fprintf(output, "%s@PJL\n@PJL SET NOTIFYBRMAINTENANCE=%s\n%s"
                   "%s@PJL\n@PJL USTATUS DEVICE=%s \n%s",
                   uel, state, uel, uel, state, uel) >= 0 &&
           fflush(output) == 0;
}

static int report_levels(FILE *output)
{
    int levels[INK_COUNT] = {-1, -1, -1, -1};
    char bidi = CUPS_SC_BIDI_NOT_SUPPORTED;
    int length = sizeof(bidi);
    int ok = 1;
    const char *message = "The CUPS USB backend did not provide a bidirectional connection.";
    if (cupsSideChannelDoRequest(CUPS_SC_CMD_GET_BIDI, &bidi, &length, 5) ==
        CUPS_SC_STATUS_OK && length == sizeof(bidi) && bidi == CUPS_SC_BIDI_SUPPORTED) {
        if (set_ink_notifications(output, 1) &&
            fprintf(output, "%s@PJL\n@PJL INFO BRMAINTENANCE\n%s", uel, uel) >= 0 &&
            fflush(output) == 0) {
            size_t received = read_levels(levels);
            unsigned known = 0;
            for (int i = 0; i < INK_COUNT; ++i) {
                known += levels[i] >= 0;
            }
            if (known == INK_COUNT) {
                message = "The printer reported all four ink levels.";
            } else if (known) {
                message = "The printer reported levels for some tanks.";
            } else if (received) {
                message = "The printer responded without tank levels. Check the tank windows.";
            } else {
                message = "The printer sent no ink status response. Check the tank windows.";
            }
        } else {
            ok = 0;
        }
        ok = set_ink_notifications(output, 0) && ok;
    }
    fprintf(stderr, "ATTR: marker-colors=#ff00ff,#00ffff,#ffff00,#000000 "
            "marker-levels=%d,%d,%d,%d marker-names=Magenta,Cyan,Yellow,Black "
            "marker-types=ink,ink,ink,ink\n",
            levels[INK_MAGENTA], levels[INK_CYAN], levels[INK_YELLOW], levels[INK_BLACK]);
    fprintf(stderr, "ATTR: marker-message=\"%s\"\n", message);
    return ok;
}

static int read_commands(FILE *input, FILE *job)
{
    char line[256];
    while (fgets(line, sizeof(line), input)) {
        if (!strchr(line, '\n') && !feof(input)) {
            fprintf(stderr, "ERROR: Printer command line is too long\n");
            return 0;
        }
        char *command = line + strspn(line, " \t");
        command[strcspn(command, "\r\n")] = '\0';
        size_t length = strlen(command);
        while (length && (command[length - 1] == ' ' || command[length - 1] == '\t')) {
            command[--length] = '\0';
        }
        if (!*command || *command == '#') {
            continue;
        }
        enum printer_command operation;
        if (strcasecmp(command, "PrintSelfTestPage") == 0) {
            operation = PRINT_NOZZLE_CHECK;
        } else if (strcasecmp(command, "Clean") == 0 ||
                   strcasecmp(command, "Clean All") == 0 ||
                   strcasecmp(command, "Clean Black") == 0 ||
                   strcasecmp(command, "Clean Color") == 0) {
            // The DCP-T300 Intel filter sends the all-head purge for each spelling.
            operation = CLEAN_HEADS;
        } else if (strcasecmp(command, "ReportLevels") == 0) {
            operation = REPORT_LEVELS;
        } else {
            fprintf(stderr, "ERROR: Unsupported DCP-T300 command: %s\n", command);
            return 0;
        }
        if (fputc(operation, job) == EOF) {
            return 0;
        }
    }
    return !ferror(input);
}

static int run_commands(FILE *job, FILE *output)
{
    int operation;
    while ((operation = fgetc(job)) != EOF) {
        if (operation == REPORT_LEVELS) {
            if (!report_levels(output)) {
                return 0;
            }
        } else if (!write_command(output, operation == CLEAN_HEADS ?
                                  "NORMALPURGE=ALL" : "PINCHKPRINT")) {
            return 0;
        }
    }
    return !ferror(job);
}

int main(int argc, char **argv)
{
    if (argc != 1 && argc != 6 && argc != 7) {
        fprintf(stderr, "Usage: %s [job user title copies options [file]]\n", argv[0]);
        return EXIT_FAILURE;
    }
    FILE *input = argc == 7 ? fopen(argv[6], "r") : stdin;
    FILE *job = tmpfile();
    int ok = input && job && read_commands(input, job) &&
             fflush(job) == 0 && fseek(job, 0, SEEK_SET) == 0;
    if (input && input != stdin) {
        fclose(input);
    }
    if (job) {
        ok = ok && run_commands(job, stdout);
        fclose(job);
    }
    if (!ok || fflush(stdout) != 0) {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
