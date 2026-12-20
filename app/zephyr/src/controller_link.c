/* SPDX-License-Identifier: Apache-2.0 */

/*
 * The controller link on Zephyr (Phase 21 M21-3). The UART's receive interrupt
 * fills a ring (M21-7b); a thread of its own drains it into the portable client,
 * polls the client and publishes the observation, since M21-7a the library
 * copy and since M21-7c the health and history, to single-slot mailboxes: the
 * latest value, never a queue that could fall behind. Commands come from the
 * GUI context through a two-slot mailbox (M21-5); a history read through a flag. Only the GUI context reads the mailboxes, without waiting,
 * and only it touches LVGL (ADR-0005). Nothing here waits on the controller.
 */

#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/ring_buffer.h>

#include <furnace_hmi/controller_client.h>

#include "controller_link.h"

#if defined(HMI_TEST_LINK_CHECKPOINT)
#if !defined(CONFIG_ZTEST) || !defined(CONFIG_ARCH_POSIX)
#error "Link stall injection is restricted to native test builds"
#endif
void hmi_test_link_completed(void);
#endif

#define LINK_POLL_MS 5
/* Below the GUI thread (main, priority 0): the link never preempts drawing. */
#define LINK_PRIORITY K_PRIO_PREEMPT(2)
#define LINK_STACK_SIZE 4096
/* The age of what is shown stays within this, even when nothing else changes. */
#define PUBLISH_INTERVAL_MS 200U
/* The console trace: every change of link or availability, and at most once a second else. */
#define TRACE_INTERVAL_MS 1000U

static const struct device *const link_uart = DEVICE_DT_GET(DT_NODELABEL(controller_link));

static furnace_hmi_controller_client_t client;

static K_MUTEX_DEFINE(mailbox_lock);
static furnace_hmi_controller_observation_t mailbox;
static uint32_t mailbox_sequence;
/* The library copy (M21-7a): published only when it changes, under the same lock. */
static furnace_hmi_controller_library_t library_mailbox;
static uint32_t library_sequence;
/* The health and history (M21-7c): published when they change, under the same lock. */
static furnace_hmi_controller_health_t health_mailbox;
static furnace_hmi_controller_history_t history_mailbox;
static furnace_hmi_controller_recording_t recording_mailbox;
/* WI-H13: the run-record listing and the opened record, published as they change. */
static furnace_hmi_controller_run_records_t run_records_mailbox;
static furnace_hmi_controller_run_record_t run_record_mailbox;
static uint32_t run_records_sequence;
static uint32_t diagnostics_sequence;
/* A history read the GUI asked for, taken by the link thread. */
static atomic_t history_wanted;
/* WI-H13-c: the filter of the history read asked for; its lock is held only to copy it. */
static K_MUTEX_DEFINE(history_filter_lock);
static furnace_hmi_history_filter_t history_filter;
static atomic_t recording_wanted;
static atomic_t run_records_wanted;
/* The record to open (its sequence), 0 when none is asked for. */
static atomic_t run_record_wanted;
/*
 * WI-A06: the editor's newest draft (handed over by the GUI, numbered draft_handed) and the
 * number the client has (draft_taken); the check is published with it, under mailbox_lock.
 */
static K_MUTEX_DEFINE(draft_lock);
static furnace_hmi_program_draft_t draft_mailbox;
static uint32_t draft_handed;
static furnace_hmi_program_check_t check_mailbox;
static uint32_t check_draft;
static uint32_t check_sequence;

/* Commands from the GUI context to the link thread: one slot each for ordinary and Stop. */
struct command_slot {
    bool full;
    furnace_hmi_command_t command;
    uint32_t submission;
};
static struct k_spinlock command_lock;
static struct command_slot command_slots[2];
static uint32_t last_submission;

K_THREAD_STACK_DEFINE(link_stack, LINK_STACK_SIZE);
static struct k_thread link_thread;

static const char *const link_names[FURNACE_HMI_LINK_COUNT] = {
    "CONNECTING", "INCOMPATIBLE", "SYNCHRONIZING", "CONNECTED", "SILENT",
};
static const char *const availability_names[] = {"UNAVAILABLE", "STALE", "CURRENT"};

/*
 * Received bytes (M21-7b): the UART's receive interrupt moves them into this ring at once, so
 * nothing is lost while the link thread sleeps or the GUI draws. A library page is about 1 KB;
 * at 115 200 baud the ring holds about 350 ms of continuous reception. A real board's UART,
 * line and rate are HW-BLOCK-006; on native_sim the driver emulates the interrupt with a thread.
 */
BUILD_ASSERT(IS_ENABLED(CONFIG_UART_INTERRUPT_DRIVEN),
             "the controller link receives by interrupt (CONFIG_UART_INTERRUPT_DRIVEN)");
#define RX_RING_SIZE 4096U
RING_BUF_DECLARE(rx_ring, RX_RING_SIZE);
static struct k_spinlock rx_lock;
/* Bytes the ring had no room for since boot; the frame check then rejects their frames. */
static uint32_t rx_lost;
/*
 * Ready with nothing to read (a closed peer: native_sim's emulation polls POLLHUP as ready and
 * would spin at the highest priority): receiving pauses, and the link thread resumes it.
 */
#define RX_RESUME_MS 100U
static bool rx_paused;

static void uart_receive(const struct device *dev, void *user_data)
{
    uint8_t chunk[64];

    (void)user_data;
    while (uart_irq_update(dev) > 0 && uart_irq_rx_ready(dev) > 0) {
        const int n = uart_fifo_read(dev, chunk, (int)sizeof(chunk));
        k_spinlock_key_t key;

        if (n <= 0) {
            uart_irq_rx_disable(dev);
            rx_paused = true;
            break;
        }
        key = k_spin_lock(&rx_lock);
        rx_lost += (uint32_t)n - ring_buf_put(&rx_ring, chunk, (uint32_t)n);
        k_spin_unlock(&rx_lock, key);
    }
}

static size_t uart_read(void *context, uint8_t *buffer, size_t capacity)
{
    k_spinlock_key_t key = k_spin_lock(&rx_lock);
    const uint32_t n = ring_buf_get(&rx_ring, buffer, (uint32_t)capacity);

    k_spin_unlock(&rx_lock, key);
    (void)context;
    return n;
}

static size_t uart_write(void *context, const uint8_t *bytes, size_t length)
{
    (void)context;
    for (size_t i = 0U; i < length; i++) {
        uart_poll_out(link_uart, bytes[i]);
    }
    return length;
}

static uint32_t new_client_session_id(void *context)
{
    uint32_t id;

    (void)context;
    do {
        id = sys_rand32_get();
    } while (id == 0U);
    return id;
}

static void publish(const furnace_hmi_controller_observation_t *observation)
{
    (void)k_mutex_lock(&mailbox_lock, K_FOREVER);
    mailbox = *observation;
    mailbox_sequence++;
    (void)k_mutex_unlock(&mailbox_lock);
}

static void publish_library(const furnace_hmi_controller_library_t *library)
{
    (void)k_mutex_lock(&mailbox_lock, K_FOREVER);
    library_mailbox = *library;
    library_sequence++;
    (void)k_mutex_unlock(&mailbox_lock);
}

static void publish_diagnostics(void)
{
    (void)k_mutex_lock(&mailbox_lock, K_FOREVER);
    health_mailbox = *furnace_hmi_controller_client_health(&client);
    history_mailbox = *furnace_hmi_controller_client_history(&client);
    recording_mailbox = *furnace_hmi_controller_client_recording(&client);
    diagnostics_sequence++;
    (void)k_mutex_unlock(&mailbox_lock);
}

static void publish_run_records(void)
{
    (void)k_mutex_lock(&mailbox_lock, K_FOREVER);
    run_records_mailbox = *furnace_hmi_controller_client_run_records(&client);
    run_record_mailbox = *furnace_hmi_controller_client_run_record(&client);
    run_records_sequence++;
    (void)k_mutex_unlock(&mailbox_lock);
}

static void publish_program_check(uint32_t draft)
{
    (void)k_mutex_lock(&mailbox_lock, K_FOREVER);
    check_mailbox = *furnace_hmi_controller_client_program_check(&client);
    check_draft = draft;
    check_sequence++;
    (void)k_mutex_unlock(&mailbox_lock);
}

/* WI-A06: the newest draft handed over, if the client does not have it yet. */
static bool take_draft(uint32_t *taken)
{
    /* Static: a draft holds a whole program, too much for the thread's stack. */
    static furnace_hmi_program_draft_t draft;
    bool newer;

    (void)k_mutex_lock(&draft_lock, K_FOREVER);
    newer = (draft_handed != *taken);
    if (newer) {
        draft = draft_mailbox;
        *taken = draft_handed;
    }
    (void)k_mutex_unlock(&draft_lock);
    if (newer) {
        (void)furnace_hmi_controller_client_check_program(&client, &draft);
    }
    return newer;
}

/* Submit what the GUI context handed over; the client reports each outcome. */
static void take_commands(void)
{
    /* Static: a command holds a whole program (M21-7a), too much for the thread's stack. */
    static struct command_slot taken[2];
    k_spinlock_key_t key = k_spin_lock(&command_lock);

    for (size_t i = 0U; i < 2U; i++) {
        taken[i].full = command_slots[i].full;
        if (taken[i].full) {
            taken[i] = command_slots[i];
            command_slots[i].full = false;
        }
    }
    k_spin_unlock(&command_lock, key);
    if (taken[1].full) {
        (void)furnace_hmi_controller_client_submit(&client, &taken[1].command,
                                                   taken[1].submission);
        /*
         * The operator pressed Stop after this command, before it was sent: it is
         * dropped, never sent after the Stop (review F2).
         */
        if (taken[0].full) {
            furnace_hmi_controller_client_refuse(&client, &taken[0].command, taken[0].submission,
                                                 FURNACE_HMI_COMMAND_LOCAL_SUPERSEDED_BY_STOP);
        }
    } else if (taken[0].full) {
        (void)furnace_hmi_controller_client_submit(&client, &taken[0].command,
                                                   taken[0].submission);
    }
}

/*
 * One line, key=value, for people and for tools/controller_link_demo.py. library:
 * state/revision/count/controller revision; proposal: state/transaction; health:
 * valid/current/overall; history: state/count/reading/the three logs' states; recording (WI-H13):
 * valid/reading/streams/retries.
 */
static void trace(const furnace_hmi_controller_observation_t *o,
                  const furnace_hmi_controller_library_t *l)
{
    const furnace_hmi_controller_health_t *h = furnace_hmi_controller_client_health(&client);
    const furnace_hmi_controller_history_t *y = furnace_hmi_controller_client_history(&client);
    const furnace_hmi_controller_recording_t *r = furnace_hmi_controller_client_recording(&client);

    printk("hmi-link: link=%s availability=%s client=%08x session=%02x%02x%02x%02x "
           "changes=%u fw=%u boot=%u proto=%u.%u hello=%u status=%u temp=%d validity=%u "
           "age=%u measurement=%u qualified=%u run_state=%u run=%u inhibited=%u latched=%u "
           "unack=%u faults=%u outdated=%u fresh=%u ready=%u requests=%u request_state=%u "
           "gaps=%u regressions=%u incomplete=%u caps_rejected=%u dropped=%u "
           "command=%u/%u/%u/%u stop=%u/%u/%u library=%u/%u/%u/%u proposal=%u/%u rx_lost=%u "
           "health=%u/%u/%u history=%u/%u/%u/%u/%u/%u recording=%u/%u/%u/%u\n",
           link_names[o->link], availability_names[o->availability],
           (unsigned int)o->client_session_id, o->session_id[0], o->session_id[1],
           o->session_id[2], o->session_id[3], (unsigned int)o->controller_session_changes,
           (unsigned int)o->firmware_id, (unsigned int)o->boot_count, o->controller_proto_major,
           o->controller_proto_minor, o->hello_result, (unsigned int)o->status_sequence,
           (int)o->temperature_decicelsius, o->temperature_validity,
           (unsigned int)o->temperature_age_ms, o->measurement_state,
           (unsigned int)o->measurement_qualified_s, o->run_state, (unsigned int)o->run_id,
           o->heating_inhibited ? 1U : 0U, o->latched_class, o->unacknowledged_faults,
           o->faults_valid ? (unsigned int)o->fault_count : 0U, o->faults_outdated ? 1U : 0U,
           o->session_fresh ? 1U : 0U, o->store_readiness, (unsigned int)o->snapshots_requested,
           o->snapshot_request, (unsigned int)o->event_gaps,
           (unsigned int)o->status_regressions, (unsigned int)o->snapshots_incomplete,
           (unsigned int)o->capabilities_rejected, (unsigned int)o->frames_dropped,
           o->command.kind, o->command.state, o->command.reason, o->command.unresolved_cause,
           o->stop.state, o->stop.reason, o->stop.unresolved_cause, l->state,
           (unsigned int)l->library_revision, l->count, (unsigned int)o->library_revision,
           o->start_proposal.state, (unsigned int)o->start_proposal.transaction_id,
           (unsigned int)rx_lost, h->valid ? 1U : 0U, h->current ? 1U : 0U, h->overall, y->state,
           y->count, y->reading ? 1U : 0U, y->logs[0].state, y->logs[1].state, y->logs[2].state,
           r->valid ? 1U : 0U, r->reading ? 1U : 0U, r->count, (unsigned int)r->retries);
}

static void link_main(void *p1, void *p2, void *p3)
{
    const furnace_hmi_controller_client_config_t config = {
        .port = {.read = uart_read, .write = uart_write, .context = NULL},
        .new_client_session_id = new_client_session_id,
        .id_context = NULL,
    };
    uint32_t published_generation;
    uint32_t published_library;
    uint32_t published_diagnostics;
    uint32_t published_run_records;
    uint32_t published_check;
    uint32_t draft_taken = 0U;
    uint32_t last_publish;
    uint32_t last_trace;
    uint32_t rx_paused_at = 0U;
    furnace_hmi_link_state_t traced_link = FURNACE_HMI_LINK_COUNT;
    furnace_hmi_state_availability_t traced_availability = FURNACE_HMI_STATE_AVAILABILITY_COUNT;

    (void)p1;
    (void)p2;
    (void)p3;
    furnace_hmi_controller_client_init(&client, &config, k_uptime_get_32());
    published_generation = furnace_hmi_controller_client_generation(&client) - 1U;
    published_library = furnace_hmi_controller_client_library_generation(&client) - 1U;
    published_diagnostics = furnace_hmi_controller_client_diagnostics_generation(&client) - 1U;
    published_run_records = furnace_hmi_controller_client_run_records_generation(&client) - 1U;
    published_check = furnace_hmi_controller_client_program_check_generation(&client);
    last_publish = k_uptime_get_32();
    last_trace = last_publish;

    for (;;) {
        const uint32_t now = k_uptime_get_32();
        const furnace_hmi_controller_observation_t *o;

        if (rx_paused && (uint32_t)(now - rx_paused_at) >= RX_RESUME_MS) {
            rx_paused = false;
            uart_irq_rx_enable(link_uart);
        } else if (!rx_paused) {
            rx_paused_at = now;
        }
        if (atomic_cas(&history_wanted, 1, 0)) {
            furnace_hmi_history_filter_t filter = {0};

            (void)k_mutex_lock(&history_filter_lock, K_FOREVER);
            filter = history_filter;
            (void)k_mutex_unlock(&history_filter_lock);
            (void)furnace_hmi_controller_client_read_history_filtered(&client, &filter);
        }
        if (atomic_cas(&recording_wanted, 1, 0)) {
            (void)furnace_hmi_controller_client_read_diag_config(&client);
        }
        if (atomic_cas(&run_records_wanted, 1, 0)) {
            (void)furnace_hmi_controller_client_read_run_records(&client);
        }
        {
            const atomic_val_t sequence = atomic_set(&run_record_wanted, 0);

            if (sequence != 0) {
                (void)furnace_hmi_controller_client_open_run_record(&client, (uint32_t)sequence);
            }
        }
        (void)take_draft(&draft_taken);
        furnace_hmi_controller_client_poll(&client, now);
        take_commands();
        o = furnace_hmi_controller_client_observation(&client);
        if (furnace_hmi_controller_client_generation(&client) != published_generation ||
            (uint32_t)(now - last_publish) >= PUBLISH_INTERVAL_MS) {
            publish(o);
            published_generation = furnace_hmi_controller_client_generation(&client);
            last_publish = now;
        }
        if (furnace_hmi_controller_client_library_generation(&client) != published_library) {
            publish_library(furnace_hmi_controller_client_library(&client));
            published_library = furnace_hmi_controller_client_library_generation(&client);
        }
        if (furnace_hmi_controller_client_diagnostics_generation(&client) != published_diagnostics) {
            publish_diagnostics();
            published_diagnostics = furnace_hmi_controller_client_diagnostics_generation(&client);
        }
        if (furnace_hmi_controller_client_run_records_generation(&client) != published_run_records) {
            publish_run_records();
            published_run_records = furnace_hmi_controller_client_run_records_generation(&client);
        }
        if (furnace_hmi_controller_client_program_check_generation(&client) != published_check) {
            publish_program_check(draft_taken);
            published_check = furnace_hmi_controller_client_program_check_generation(&client);
        }
        if (o->link != traced_link || o->availability != traced_availability ||
            (uint32_t)(now - last_trace) >= TRACE_INTERVAL_MS) {
            trace(o, furnace_hmi_controller_client_library(&client));
            traced_link = o->link;
            traced_availability = o->availability;
            last_trace = now;
        }
#if defined(HMI_TEST_LINK_CHECKPOINT)
        /* SIMULATION ONLY. All publications completed, no lock held. */
        hmi_test_link_completed();
#endif
        k_msleep(LINK_POLL_MS);
    }
}

int furnace_hmi_controller_link_start(void)
{
    if (!device_is_ready(link_uart)) {
        return -ENODEV;
    }
    if (uart_irq_callback_set(link_uart, uart_receive) != 0) {
        return -ENOTSUP;
    }
    uart_irq_rx_enable(link_uart);
    (void)k_thread_create(&link_thread, link_stack, K_THREAD_STACK_SIZEOF(link_stack), link_main,
                          NULL, NULL, NULL, LINK_PRIORITY, 0, K_NO_WAIT);
    k_thread_name_set(&link_thread, "controller_link");
    return 0;
}

bool furnace_hmi_controller_link_take(furnace_hmi_controller_observation_t *out, uint32_t *seen)
{
    bool taken = false;

    if (k_mutex_lock(&mailbox_lock, K_NO_WAIT) != 0) {
        return false;
    }
    if (mailbox_sequence != *seen) {
        *out = mailbox;
        *seen = mailbox_sequence;
        taken = true;
    }
    (void)k_mutex_unlock(&mailbox_lock);
    return taken;
}

bool furnace_hmi_controller_link_take_library(furnace_hmi_controller_library_t *out,
                                              uint32_t *seen)
{
    bool taken = false;

    if (k_mutex_lock(&mailbox_lock, K_NO_WAIT) != 0) {
        return false;
    }
    if (library_sequence != *seen) {
        *out = library_mailbox;
        *seen = library_sequence;
        taken = true;
    }
    (void)k_mutex_unlock(&mailbox_lock);
    return taken;
}

bool furnace_hmi_controller_link_take_diagnostics(furnace_hmi_controller_health_t *health,
                                                  furnace_hmi_controller_history_t *history,
                                                  furnace_hmi_controller_recording_t *recording,
                                                  uint32_t *seen)
{
    bool taken = false;

    if (k_mutex_lock(&mailbox_lock, K_NO_WAIT) != 0) {
        return false;
    }
    if (diagnostics_sequence != *seen) {
        *health = health_mailbox;
        *history = history_mailbox;
        *recording = recording_mailbox;
        *seen = diagnostics_sequence;
        taken = true;
    }
    (void)k_mutex_unlock(&mailbox_lock);
    return taken;
}

void furnace_hmi_controller_link_read_history(const furnace_hmi_history_filter_t *filter)
{
    const furnace_hmi_history_filter_t whole = {0};

    (void)k_mutex_lock(&history_filter_lock, K_FOREVER);
    history_filter = filter != NULL ? *filter : whole;
    (void)k_mutex_unlock(&history_filter_lock);
    (void)atomic_set(&history_wanted, 1);
}

void furnace_hmi_controller_link_read_recording(void)
{
    (void)atomic_set(&recording_wanted, 1);
}

bool furnace_hmi_controller_link_take_run_records(furnace_hmi_controller_run_records_t *records,
                                                  furnace_hmi_controller_run_record_t *record,
                                                  uint32_t *seen)
{
    bool taken = false;

    if (k_mutex_lock(&mailbox_lock, K_NO_WAIT) != 0) {
        return false;
    }
    if (run_records_sequence != *seen) {
        *records = run_records_mailbox;
        *record = run_record_mailbox;
        *seen = run_records_sequence;
        taken = true;
    }
    (void)k_mutex_unlock(&mailbox_lock);
    return taken;
}

void furnace_hmi_controller_link_read_run_records(void)
{
    (void)atomic_set(&run_records_wanted, 1);
}

void furnace_hmi_controller_link_open_run_record(uint32_t sequence)
{
    (void)atomic_set(&run_record_wanted, (atomic_val_t)sequence);
}

uint32_t furnace_hmi_controller_link_check_program(const furnace_hmi_program_draft_t *draft)
{
    uint32_t number;

    (void)k_mutex_lock(&draft_lock, K_FOREVER);
    draft_mailbox = *draft;
    draft_handed = (draft_handed == UINT32_MAX) ? 1U : draft_handed + 1U;
    number = draft_handed;
    (void)k_mutex_unlock(&draft_lock);
    return number;
}

bool furnace_hmi_controller_link_take_program_check(furnace_hmi_program_check_t *check,
                                                    uint32_t *draft, uint32_t *seen)
{
    bool taken = false;

    if (k_mutex_lock(&mailbox_lock, K_NO_WAIT) != 0) {
        return false;
    }
    if (check_sequence != *seen) {
        *check = check_mailbox;
        *draft = check_draft;
        *seen = check_sequence;
        taken = true;
    }
    (void)k_mutex_unlock(&mailbox_lock);
    return taken;
}

uint32_t furnace_hmi_controller_link_submit(const furnace_hmi_command_t *command)
{
    struct command_slot *slot = &command_slots[furnace_hmi_command_is_stop(command->kind) ? 1 : 0];
    uint32_t submission = 0U;
    k_spinlock_key_t key = k_spin_lock(&command_lock);

    if (!slot->full) {
        last_submission = (last_submission == UINT32_MAX) ? 1U : last_submission + 1U;
        submission = last_submission;
        slot->full = true;
        slot->command = *command;
        slot->submission = submission;
    }
    k_spin_unlock(&command_lock, key);
    return submission;
}
