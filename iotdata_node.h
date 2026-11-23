/* iotdata_node.h
 *
 * System TLV definitions for iotdata NODES (gateways, relays, sensors).
 *
 * Every iotdata node has a station id, and every node must support these TLVs. They ride in
 * ordinary iotdata packets, so they can be sent unicast or broadcast, and are independent of the
 * packet's variant -- a node speaks this regardless of what telemetry it produces.
 *
 * This header owns the SYSTEM type and key identifiers and the helpers for them. The framing
 * itself -- how a key-value pair is laid out -- lives in iotdata_fields.h and knows nothing about
 * these assignments. That split is deliberate: proprietary types and keys use the same framing
 * without needing anything from here.
 *
 * ---------------------------------------------------------------------------------------------
 * TYPES  (TLV type field, 6 bits)
 *
 *   bit 5 clear  SYSTEM, assigned below (0x00..0x1F).
 *   bit 5 set    PROPRIETARY, free for a vendor or application (0x20..0x3F).
 *
 * KEYS  (the K of a key-value pair, 1 byte)
 *
 *   bit 7 clear  SYSTEM, assigned below, per type -- key numbering restarts for each type.
 *   bit 7 set    PROPRIETARY, free for a vendor or application.
 *
 * Both fields split on their own top bit, so it is one rule at two widths: 32 system types and
 * 128 system keys per type, with the same again for proprietary use.
 *
 * A reader walks pairs it does not recognise and skips them (the length makes this safe), so a
 * new key never breaks an older peer, and proprietary keys coexist with system ones. Use
 * iotdata_tlv_type_is_system() / iotdata_tlv_key_is_system() to tell them apart.
 *
 * ---------------------------------------------------------------------------------------------
 * ENCODING
 *
 * These TLVs use the "kvr" framing (iotdata_fields.h): [K u8][L u8][V ...L bytes], carried in a
 * TLV whose FMT bit is RAW. Values are binary, with the width implied by the key -- see the
 * per-key comments and iotdata_node_key_width(). Build with iotdata_kvr_*, walk with
 * iotdata_kvr_next().
 *
 * The "kvs" text framing (FMT_STRING) exists in iotdata_fields.h but is NOT used by the system
 * TLVs: the 6-bit string alphabet is [A-Za-z0-9 ] with no punctuation, so it cannot carry a
 * dotted version, a negative temperature, or CSV. Node handling assumes kvr throughout.
 *
 * A value whose width does not match what the key expects is not fatal: the iotdata_kvr_* readers
 * return the caller's default, so a peer that encodes a key oddly degrades a field rather than
 * the packet.
 *
 * ---------------------------------------------------------------------------------------------
 * CONTROL
 *
 * Each control command is its own key; a single CONTROL TLV may therefore carry several commands,
 * and each command's value is that command's own argument encoding (sub-command, operation,
 * arguments -- defined per command, opaque here). Two rules:
 *
 *   - commands execute in WIRE ORDER, so e.g. "clear diagnostics" then "reboot" does both;
 *   - an unrecognised command key is SKIPPED, not an error -- which is what lets a mixed-vintage
 *     fleet accept a packet containing commands only some of them implement.
 *
 * Requests are not correlated with a token: a requester simply waits for the corresponding TLV to
 * arrive, and treats solicited and unsolicited (periodic) reports identically.
 *
 * ---------------------------------------------------------------------------------------------
 * DOWN: addressing a command to a node
 *
 * iotdata is one-way telemetry: a frame's station field says who SENT it, and the 32-bit header is
 * fully allocated, so there is no destination field to add one to. A frame whose sequence is
 * IOTDATA_SEQUENCE_DOWN (0xFFFF) inverts the meaning of that one field: the station is who
 * the frame is FOR. A node processes such a frame if the station is its own or
 * IOTDATA_STATION_BROADCAST, and ignores it otherwise. Nothing else about the frame changes, so a
 * downstream frame is decoded by an ordinary decoder and carries ordinary system TLVs.
 *
 * This is deliberately not routed. A downstream frame is transmitted by whoever has it -- usually
 * a gateway -- and any relay that hears one holds a single copy per target station and rebroadcasts
 * it. A relay compares an inbound downstream frame against the one it is already holding for that
 * target: identical means it is the echo of its own or a neighbour's rebroadcast, so it is ignored;
 * different means a newer command has superseded the old one, so it replaces it and is sent on.
 * That single comparison is both the loop-breaker and the supersede rule, and it bounds propagation
 * at one transmission per relay without needing a hop count -- which is just as well, because the
 * header has no room for one either.
 *
 * Held frames are never evicted on a timer, only oldest-first when the table is full. A sensor
 * buried under snow for a week therefore still collects its pending diagnostics request on the day
 * it comes back, which is exactly when it is wanted. Indefinite hold is only safe because commands
 * are expected to be IDEMPOTENT and state-relative rather than imperative -- "clear diagnostics up
 * to record N", not "clear diagnostics" -- so a stale command that finally lands is a no-op rather
 * than a surprise. There is no acknowledgement anywhere in this path; idempotence is what replaces
 * it. Design new control keys accordingly.
 *
 * Broadcast cannot be held -- no station ever transmits as IOTDATA_STATION_BROADCAST, so there is
 * no arrival to trigger delivery on. Broadcast downstream is therefore immediate-only, and should
 * be confined to the read-only requests.
 *
 * ---------------------------------------------------------------------------------------------
 * RECEIVE: when a node can be reached
 *
 * Most nodes are asleep. A sensor transmits and returns to deep sleep with its radio off, so a
 * downstream frame aimed at it lands on a deaf node. RECEIVE is how a node says otherwise: it
 * appears in a node's own outbound frame and means "I am listening after this one". Whoever hears
 * that frame and is holding something for that station sends it then.
 *
 * The node decides. Only it knows its power budget, and only it knows whether it is configured to
 * accept firmware; nothing upstream needs to model any of that, because a node that does not want
 * to be reached simply never sends RECEIVE and is never sent to. That is also the default -- the
 * TLV is absent, and costs nothing.
 *
 * Every key is optional, so an empty RECEIVE TLV is a complete and useful message: "listening, for
 * anything, for as long as I choose". That is two bytes on the wire, which is the smallest thing
 * this format can express, and far less than the receive window it announces costs in energy. A
 * node with more to say adds DURATION (so a sender can skip a window too short for the frame it is
 * holding) and TYPES (so a node that declines firmware is not sent any).
 *
 * ---------------------------------------------------------------------------------------------
 * SIZE
 *
 * A TLV's length field is 8 bits, so one TLV carries at most 255 bytes, and a packet at most
 * IOTDATA_TLV_MAX of them -- less on a radio link, where the frame bounds the whole packet.
 * Anything larger (diagnostics records, firmware content) is therefore split across packets by
 * the sending node, in a manner chosen by that node and defined per TLV type; the TLV layer
 * provides no fragmentation of its own.
 */

#ifndef IOTDATA_NODE_H
#define IOTDATA_NODE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "iotdata.h" /* iotdata_variant_def_t and the presence-slot geometry, for VARIANT */

/* -------------------------------------------------------------------------
 * System TLV types
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_TLV_RECEIVE               0x00 /* when this node can be reached (see RECEIVE above)  */
#define IOTDATA_NODE_TLV_VERSION               0x01 /* what this node IS: firmware, hardware, platform    */
#define IOTDATA_NODE_TLV_VARIANT               0x02 /* which telemetry variant it is producing            */
#define IOTDATA_NODE_TLV_STATUS                0x04 /* how it is DOING: uptime, restarts, supply, heap    */
#define IOTDATA_NODE_TLV_CONFIG                0x05 /* settable operating parameters                      */
#define IOTDATA_NODE_TLV_CONTROL               0x03 /* commands TO a node, and its command inventory      */
#define IOTDATA_NODE_TLV_DIAGNOSTICS           0x06 /* recorded diagnostic data (blackbox)                */
#define IOTDATA_NODE_TLV_CONTENT               0x07 /* bulk payload: firmware image, user data            */
#define IOTDATA_NODE_TLV_DISCRIMINATOR         0x08 /* opaque bytes; a hash-changer                       */
#define IOTDATA_NODE_TLV_SETTINGS              0x09 /* the PROTOCOL's own settings: read and write        */
#define IOTDATA_NODE_TLV_SYSTEM_LAST           IOTDATA_NODE_TLV_SETTINGS
#define IOTDATA_NODE_TLV_SYSTEM_COUNT          (IOTDATA_NODE_TLV_SYSTEM_LAST + 1)
#define IOTDATA_NODE_TLV_NONE                  0xFF /* sentinal, not encodeable */

/* -------------------------------------------------------------------------
 * RECEIVE keys (0x00)
 *
 * All optional -- an empty RECEIVE means "listening, for anything, for a period I am not telling
 * you". A sender holding a frame for this node transmits it on hearing this TLV.
 *
 * DELAY_S is how a node says the window is not NOW. A sensor that transmits once or twice a day can
 * piggyback "and I will be listening this evening" onto a reading it was sending anyway, instead of
 * waking at the chosen hour to send a bare RECEIVE for no other reason. ABSENT MEANS ZERO MEANS NOW,
 * which is the normal case and costs nothing on the air.
 *
 * It is u32 because its cap does not fit u16 seconds (18.2h) -- and it is seconds, not minutes,
 * because a countdown to a window has to resolve at least as finely as the window it precedes.
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_RECEIVE_DURATION_S        0x00                   /* u16 seconds the receiver stays on                 */
#define IOTDATA_NODE_RECEIVE_TYPES             0x01                   /* u32 bitmask, bit N = "I accept TLV type N"        */
#define IOTDATA_NODE_RECEIVE_DELAY_S           0x02                   /* u32 seconds until it opens; absent = 0 = now      */
#define IOTDATA_NODE_RECEIVE_DELAY_S_MAX       (2u * 24u * 60u * 60u) /* safety measure */

/* -------------------------------------------------------------------------
 * VERSION keys (0x01)
 *
 * FOUR BUCKETS AND AN INVENTORY. The split is the one every device-information standard arrives
 * at -- BLE's Device Information Service, LwM2M's Device object, Matter's Basic Information all
 * carry a hardware revision, the software beneath the application, the application itself, and an
 * identity -- because those four change independently. Reflashing the SDK does not change the
 * board; swapping the board does not change the SDK; neither touches the serial.
 *
 * The grammars are fixed, because these strings are parsed and compared, not just displayed:
 *
 *   hardware      board/arch            "esp32c3/riscv32"  "pizero/armv6l"  "pc/x86_64"
 *   firmware      stack/version[+low]   "idf/6.1+bl1.20"   "linux/6.12.96"
 *   software      app/semver/stamp      "gateway/1.0.0/202609231743"
 *   serial        hex, no separators    "DC326291ACF3"
 *   capabilities  16-bit entries        see iotdata_node_version.h
 *   image         16 raw bytes          truncated sha256 -- the one BINARY value in here
 *
 * THE STAMP IS THE ORDERING KEY. `stamp` is yyyymmddhhmm, fixed width, so a plain string compare
 * of two `software` values from the SAME app orders them by build time -- which is why there is no
 * separate numeric version field of the kind Matter and ESP-IDF carry for exactly that purpose.
 * The SEMVER is normative and says which release line a build tracks; it is NOT the ordering key
 * and must never be compared as one (`rc10` sorts below `rc9`, and a dev build off 1.4.3 is not
 * "newer" than 1.4.3). Compare stamps; display semvers.
 *
 * AND THE IMAGE HASH, BECAUSE A NUMBER CAN LIE. Everything above is DECLARED: the app name, the
 * semver and the stamp are build inputs, so two different binaries can report the same triple --
 * a rebuild of edited sources inside the same minute, a stamp passed by hand, a tree that was
 * dirty. The image hash is DERIVED FROM THE BYTES THAT ARE RUNNING and cannot be any of those
 * things. It answers three questions the triple only appears to: is this the binary I shipped,
 * is it still intact, and is it the base this delta was cut against.
 *
 * It is also the integrity check falling out for free. A platform that can hash its own image
 * generally verifies it while doing so (the ESP32's partition digest is recomputed and compared
 * against the one the image carries), so a node that cannot produce the key is telling you
 * something: ABSENT IS MEANINGFUL, and it means "my image did not verify, or I cannot read it".
 * Present and unexpected means a binary nobody meant to ship. Both are better than silence.
 *
 * No library version. It would say nothing the stamp does not: the library compiles from the same
 * tree as the application, so one stamp identifies both. And the protocol does not need one --
 * unknown TLV types and unknown keys are skipped and counted rather than fatal, and evolution is
 * by reservation, so there is no version gate for a peer to fail.
 *
 * CAPABILITIES ARE STATIC PROPERTIES; CONTROL IS OPERATIVE ACTIONS. The two must not be derived
 * from one another. "I have mesh capability" is a property and belongs here; "stop meshing" is an
 * action and belongs in CONTROL. A node may have a capability it exposes no command for, and a
 * command that matches no declared capability.
 *
 * The entries are 16 bits, [key:4][mask:12], so rule (a) applies twice over: keys 0..7 are system
 * and 8..15 the implementer's, and within each key bits 0..5 are system and 6..11 the
 * implementer's. The keys and bits themselves live in iotdata_node_version.h; two are worth
 * knowing about from here, because other parts of the protocol turn on them:
 *
 *   FEATURES / MESH            this node runs a mesh, so its STATUS carries the 0x40..0x7F range
 *                              and its CONTROL accepts the MESH subject
 *   FEATURES / CONFIG_PERSIST  this node's APPLICATION configuration survives a power cycle.
 *                              Protocol configuration always does and needs no declaration; only
 *                              the device's own settings are in question, and a manager that sees
 *                              this absent knows to re-apply them after a restart (which it spots
 *                              from STATUS's `restarts` and `uptime`).
 *
 * Everything is built by iotdata_node_version.h, which owns the per-platform detection and the
 * encoding. An application should not assemble these itself.
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_VERSION_HARDWARE          0x00 /* "board/arch"                                   */
#define IOTDATA_NODE_VERSION_FIRMWARE          0x01 /* "stack[+low]": what runs beneath the app       */
#define IOTDATA_NODE_VERSION_SOFTWARE          0x02 /* "app/semver/stamp"                             */
#define IOTDATA_NODE_VERSION_SERIAL            0x03 /* stable per-device id, never a removable NIC    */
#define IOTDATA_NODE_VERSION_CAPABILITIES      0x04 /* 16-bit entries: [key:4][mask:12], big-endian   */
#define IOTDATA_NODE_VERSION_IMAGE             0x05 /* 16 RAW BYTES: the running image's hash         */
#define IOTDATA_NODE_VERSION_IMAGE_BYTES       16

/* -------------------------------------------------------------------------
 * VARIANT keys (0x02)
 *
 * A VARIANT ID IS LOCAL. A FIELD ID IS GLOBAL. That is the whole design and everything follows
 * from it. The variant number in a frame's header, and the presence map it selects, mean something
 * only on the node that SENT them: node A's variant 3 and node B's variant 3 are unrelated. What
 * is shared across the system is the identity of a FIELD -- "air temperature in centi-degrees" is
 * the same thing everywhere. This TLV translates one node's local numbering into global terms, so
 * a decoder that has never met this node can read its telemetry.
 *
 * TWO KEYS, EACH REPEATED ONCE PER VARIANT:
 *
 *   ENTRY  [ variant:u8 ][ field id:u16 ] *      what a decoder needs
 *   NAMES  [ variant:u8 ][ name NUL ] [ name NUL ] *   what a PERSON needs
 *
 * The key used to BE the variant number, which was neat and spent the whole key space on one
 * thing -- leaving nowhere to put anything else about a variant. Carrying the number in the value
 * costs one byte and buys the second key.
 *
 * Ids are POSITIONAL: index N is the field carried by presence slot N, and an unused slot in the
 * MIDDLE is IOTDATA_NODE_VARIANT_FIELD_NONE rather than skipped, because dropping it would shift
 * every slot after it. TRAILING empty slots ARE dropped -- nothing follows them to shift -- so a
 * slot beyond the value's length reads as NONE.
 *
 * NAMES are the variant's own name, then one per slot in the same order. They are DESCRIPTIVE and
 * advisory: a decoder works from the ids alone, and nothing may depend on a name being present,
 * spelled a particular way, or unique. A name that does not fit the value is dropped from the tail
 * the same way an empty slot is, so a reader takes an absent name as "not stated".
 *
 * NAMES ARE NOT SENT BY DEFAULT. An unqualified request answers with ENTRY alone, because the ids
 * are what make telemetry readable and the names are several times their size -- the same trade
 * STATUS makes when its default scope leaves out the tables. A caller that wants them asks:
 *
 *   request(VARIANT)                 -> ENTRY for every variant
 *   request(VARIANT, NAMES)          -> NAMES for every variant
 *   request(VARIANT, ENTRY, NAMES)   -> both
 *
 * A node with no telemetry variants at all, a gateway or a relay, sends the TLV EMPTY rather than
 * omitting it: "I produce none" is an answer. And a node reports what it PRODUCES, not what its
 * compiled-in tables let it DECODE -- a gateway holds the maps of every node it reads.
 *
 * Variant 15 never appears: it is the mesh variant and carries no telemetry.
 *
 * CHUNKING: a whole suite need not fit one packet, so a node emits as many as fit and conts in
 * the next. No fragmentation is needed, because each pair is self-contained: one either arrives
 * whole or arrives later, receiving one twice is harmless, and the receiver merges by variant id.
 * What tells a receiver it has them ALL is PARTIAL, which is why there is no manifest here.
 *
 * WHERE AN ID COMES FROM: iotdata_fields.h gives every field an IOTDATA_FIELD_ID_ of its own,
 * fixed and independent of what a build enabled, and iotdata_node_variant_field_id() below turns
 * this build's iotdata_field_type_t into one. It has to be that way round: the enum is dense, it
 * doubles as a bit position in the presence mask, and it shifts the moment another field is
 * enabled -- so the enum is a handle inside one program, and the identifier is the thing that can
 * be put on a wire. An id may be kept and compared between nodes; an enum value may not.
 *
 * STILL OPEN: the identifiers are assigned by hand in iotdata_fields.h, so nothing yet proves two
 * fields were not given the same one. There is also no shared document of them -- the base
 * protocol does not need one, since a point-to-point, mesh or relay implementation works entirely
 * from its own compiled-in fields, and this TLV is what gives a local map a wider meaning. Both
 * belong with the generator work, where the whole set is visible at once.
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_VARIANT_ENTRY             0x00 /* [variant:u8][field id:u16]*                        */
#define IOTDATA_NODE_VARIANT_NAMES             0x01 /* [variant:u8][variant name NUL][field name NUL]*    */

/* All ones, the sentinel convention: a slot carrying nothing, and what a reader gets for any slot
   past the end of a value. */
#define IOTDATA_NODE_VARIANT_FIELD_NONE        0xFFFFu
/* The upper half of the id space is the implementer's, by the same rule as every other space. */
#define IOTDATA_NODE_VARIANT_FIELD_PROPRIETARY 0x8000u
/* Not a variant: what a malformed value reads as. Variant numbers are 0..14. */
#define IOTDATA_NODE_VARIANT_NONE              0xFFu
/* FIELD_NONE was defined again here, identically. A redefinition to the same value is legal, so
   nothing complained -- and it was one edit from being two different values that still compiled. */

/* -------------------------------------------------------------------------
 * CONTROL keys (0x03)
 *
 * TWO KEYS, AND EVERYTHING ELSE IS VOCABULARY.
 *
 *   REQUEST   value: [ subject ][ subject-specific selection ... ]
 *   CONTROL   value: [ subject ][ action ][ subject-specific arguments ... ]
 *
 * An empty selection is the unqualified request -- "everything you have for that subject". A
 * non-empty one is read by the subject, because each subject owns its inner protocol: STATUS reads
 * it as a scope byte, and a proprietary subject reads it however its vendor likes.
 *
 * This replaces a scheme where a command key was DERIVED from the type as (type << 3), reserving
 * eight keys per type. That had three problems and the third is the one that mattered:
 *
 *   - it spent half the system key space on eight types, mostly on slots nothing used
 *   - it collided: RECEIVE is type 0x00, so its derived request key was 0x00, which was REBOOT
 *   - it could not address the PROPRIETARY half at all. Type 0x2A derives 0x150, off the end of a
 *     byte, so a vendor's own types were unrequestable -- which quietly contradicted the rule that
 *     the upper half of every space belongs to the implementer.
 *
 * It also gave a QUALIFIED request nowhere to live: VERSION_REQUEST took no value, so "tell me
 * just your serial" was unsayable. Now it is [ VERSION ][ SERIAL ].
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_CONTROL_REQUEST           0x00 /* [subject][selection...]                 */
#define IOTDATA_NODE_CONTROL_CONTROL           0x01 /* [subject][action][args...]              */

/* -------------------------------------------------------------------------
 * SUBJECTS
 *
 * A subject is a superset of a TLV type. Most subjects ARE types, but setting a station id is
 * about no type at all, and neither is blocking a station -- so the byte addresses a wider space:
 *
 *   0x00..0x3F  the TLV types, verbatim, keeping their own system/proprietary split
 *   0x40..0x7F  system subjects that are NOT types
 *   0x80..0xFF  proprietary subjects
 *
 * That gives the mesh an honest home. It was never a TLV type -- its state is reported inside
 * STATUS's upper key range -- so its MUTATION had nowhere to sit except bolted onto a report type.
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_SUBJECT_NODE              0x40 /* the node itself: reboot, reset, identity */
#define IOTDATA_NODE_SUBJECT_MESH              0x41 /* the mesh: peers, filters                 */
#define IOTDATA_NODE_SUBJECT_PROPRIETARY       0x80

static inline bool iotdata_node_subject_is_type(const uint8_t subject) {
    return subject <= IOTDATA_TLV_TYPE_MAX;
}

/* THE INVERSE OF THE NAME, over the REPORTABLE types -- which is what a name is ever used to pick:
   a subject for a reporting rule, on a console, in a config row or over the control channel. Driven
   off iotdata_node_tlv_name() rather than a list of its own, so a type added there is addressable
   by name without anyone remembering to say so twice. Returns the type, or -1.
   Spelling is forgiving the way every other name in this tree is: case does not matter and '-' and
   '_' are the same character. */
static inline int iotdata_node_tlv_from_name(const char *const want);

static inline bool iotdata_node_tlv_is_reportable(const uint8_t type) {
    switch (type) {
    case IOTDATA_NODE_TLV_RECEIVE:
    case IOTDATA_NODE_TLV_VERSION:
    case IOTDATA_NODE_TLV_VARIANT:
    case IOTDATA_NODE_TLV_CONTROL:
    case IOTDATA_NODE_TLV_STATUS:
    case IOTDATA_NODE_TLV_CONFIG:
    case IOTDATA_NODE_TLV_DIAGNOSTICS:
    case IOTDATA_NODE_TLV_CONTENT:
    case IOTDATA_NODE_TLV_SETTINGS:
        return true;
    default:
        return false;
    }
}

/* -------------------------------------------------------------------------
 * ACTIONS
 *
 * An action is scoped by its SUBJECT, exactly as a key is scoped by its type and an event id by
 * the report it belongs to. DIAGNOSTICS' `enable` and MESH's `peers-clear` cannot collide because
 * they share no namespace.
 *
 *   0x00..0x7F  the subject's own
 *   0x80..0xFF  proprietary
 *
 * EVERY ACTION IS A VERB. There is no action that assigns a value: writing one is a write, and a
 * write belongs to a mutable TYPE -- SETTINGS for the protocol's own values, CONFIG for the
 * device's. This range once had a COMMON band at 0x00..0x0F for set-trigger and get-trigger, which
 * were writes wearing a command's clothes; they are SETTINGS keys now, and the band went with them.
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_ACTION_PROPRIETARY        0x80

/* --- NODE actions ---------------------------------------------------------------------------- */
#define IOTDATA_NODE_ACTION_NODE_REBOOT        0x00 /* args: optional u16 delay seconds         */
#define IOTDATA_NODE_ACTION_NODE_RESET         0x01 /* args: identity token, then RESET_*       */
/* GO BACK TO THE OTHER SLOT, and reboot into it. A NODE action and not a CONTENT one: nothing about
 * it touches the store, and it is the same kind of thing as REBOOT and RESET -- something done to
 * the node itself. It is also the only one of the three that can brick a node outright, when there
 * is no other image to go back to, so the device half refuses rather than trying. */
#define IOTDATA_NODE_ACTION_NODE_ROLLBACK      0x02 /* no args: the previous image, and reboot  */

#define IOTDATA_NODE_RESET_FACTORY             0x00 /* wipe everything                          */
#define IOTDATA_NODE_RESET_DEFAULTS            0x01 /* configuration back to default            */

/* --- DIAG actions ---------------------------------------------------------------------------- */
#define IOTDATA_NODE_ACTION_DIAG_BBOX_ENABLE   0x00 /* args: u8 0=stop 1=start, [u8 category]   */
#define IOTDATA_NODE_ACTION_DIAG_BBOX_CLEAR    0x01 /* args: optional u32 stamp (idempotent)    */
#define IOTDATA_NODE_ACTION_DIAG_BBOX_DUMP     0x02 /* to the node's own console                */
#define IOTDATA_NODE_ACTION_DIAG_CART_ENABLE   0x03 /* args: u8 0=close 1=open the cart window  */

/* --- CONTENT actions -------------------------------------------------------------------------
 * The store's words. A content id is 24 bits (§4), so it travels as three bytes rather than
 * borrowing the u16 a station takes -- a station is 12 bits and a content id is not one. */
#define IOTDATA_NODE_ACTION_CONTENT_LIST       0x00 /* to the node's own console                */
#define IOTDATA_NODE_ACTION_CONTENT_DELETE     0x01 /* args: u24 content id                     */
#define IOTDATA_NODE_ACTION_CONTENT_INSPECT    0x02 /* args: u24 id, to the node's own console  */
#define IOTDATA_NODE_ACTION_CONTENT_VALIDATE   0x03 /* args: u24 id, reads it back and sums it  */
#define IOTDATA_NODE_ACTION_CONTENT_OTA_STATUS 0x04 /* what the firmware consumer is doing      */
#define IOTDATA_NODE_ACTION_CONTENT_OTA_APPLY  0x05 /* args: u24 id, take this one NOW          */
/* The OFFERS half: what a node says content IS, as opposed to what it is holding. §3's manifest
   has no source in the protocol -- "how a content-id comes to exist is NOT the protocol's
   business" -- so the source is a person, and these are how they reach a node. The fields are
   exactly the ones no amount of reading the file would reveal: the size and the gross hash are
   taken from the store, by the node, when it authors the entry. */
#define IOTDATA_NODE_ACTION_CONTENT_MANIFEST_SET \
    0x06                                                    /* args: u24 id, u8 encoding, u16 expiry-m, \
                                                               u24 sig-id, name NUL-terminated         */
#define IOTDATA_NODE_ACTION_CONTENT_MANIFEST_LIST      0x07 /* the offers, to the node's own console    */
#define IOTDATA_NODE_ACTION_CONTENT_ADVERTISE          0x08 /* args: u24 id, u16 audience (0xFFF = all) */
#define IOTDATA_NODE_ACTION_CONTENT_REVOKE             0x09 /* args: u24 id -- say so, then destroy it  */

/* --- NODE management actions ----------------------------------------------------------------- */
#define IOTDATA_NODE_ACTION_NODE_STATIONS_DUMP         0x00
#define IOTDATA_NODE_ACTION_NODE_FILTERS_DUMP          0x01
#define IOTDATA_NODE_ACTION_NODE_FILTERS_UPDATE        0x02 /* args: N x { u16 station, u8 FILTERS_* }  */
#define IOTDATA_NODE_ACTION_NODE_FILTERS_CLEAR         0x03 /* args: u8 FILTERS_SCOPE_*                 */

/* --- MESH mangement action ------------------------------------------------------------------- */
#define IOTDATA_NODE_ACTION_MESH_PEERS_UPDATE          0x00 /* args: N x { u16 station, u8 PEER_* }     */
#define IOTDATA_NODE_ACTION_MESH_PEERS_CLEAR           0x01 /* forget all, re-discover                  */
#define IOTDATA_NODE_ACTION_MESH_PEERS_DUMP            0x02 /* to the node's own console                */

/*
 * Peer vocabulary. Only NONE exists and probably only ever will -- a peer is discovered, not
 * configured, so there is nothing to insert. UPDATE still takes the batched { station, action }
 * shape rather than a bare station, purely so both tables are driven the same way.
 *
 * Forgetting a neighbour is not the same as blocking it: it may be rediscovered on the next
 * beacon. Use the filter table to keep it out.
 */
#define IOTDATA_NODE_CONTROL_MESH_PEER_NONE            0x00 /* forget it (may be rediscovered)         */

/*
 * Filter vocabulary. A filter is stated per station, and the table is a blacklist until something
 * is allowed, at which point it is a whitelist. Stations not named are left alone. To empty the
 * table use FILTERS_CLEAR, which takes a scope because "forget what I told you" and "forget what
 * you learned" are different requests.
 *
 * FILTERS is a STATUS subject rather than a MESH one, because a filter is not a mesh concept: any
 * node that hears traffic can refuse a station, and a gateway with no mesh has a filter table.
 */
#define IOTDATA_NODE_CONTROL_NODE_FILTERS_NONE         0x00 /* no filter: remove any entry for it      */
#define IOTDATA_NODE_CONTROL_NODE_FILTERS_BLOCK        0x01 /* blacklist: drop this station's frames   */
#define IOTDATA_NODE_CONTROL_NODE_FILTERS_ALLOW        0x02 /* whitelist: if any exist, only these     */

#define IOTDATA_NODE_CONTROL_NODE_FILTERS_SCOPE_ALL    0x00
#define IOTDATA_NODE_CONTROL_NODE_FILTERS_SCOPE_MANUAL 0x01 /* only entries a command put there     */
#define IOTDATA_NODE_CONTROL_NODE_FILTERS_SCOPE_AUTO   0x02 /* only entries the node added itself    */

/* One entry of any *_UPDATE argument: u16 station (big-endian) + u8 action. Shared by
   FILTERS_UPDATE and PEERS_UPDATE -- an encoder or decoder divides the argument length by this. */
#define IOTDATA_NODE_CONTROL_UPDATE_ENTRY_SIZE         3

/* -------------------------------------------------------------------------
 * STATUS keys (0x04)
 *
 * TWO RANGES, AND NOTHING FINER:
 *
 *   0x00..0x3F  ANY NODE  -- packed linearly from 0x00, extended as needed
 *   0x40..0x7F  THE MESH  -- packed linearly from 0x40, and only on a node that runs one
 *   0x80..0xFF  PROPRIETARY (bit 7)
 *
 * There is deliberately NO finer structure -- no scalar sub-range, no table sub-range. Keys are
 * allocated in the order they are invented and a reader is told what each one is by its keydef,
 * not by arithmetic on its number. A count key happening to sit next to its entry key is
 * incidental; nothing derives one from the other, and the mapping is the explicit table below.
 *
 * STATIONS and FILTERS are in the ANY NODE range because neither is a mesh concept: any node that
 * hears traffic has stations it can hear, and any node can refuse one. A gateway with no mesh has
 * both. Only PEERS -- who a node could route THROUGH -- is meaningless without a mesh.
 *
 * STATUS_REQUEST's value is an optional bitmask of the groups wanted, which is what lets one
 * command serve both "how are you" and the reporting that used to need its own types.
 *
 * ABSENT MEANS THE SCALARS, not everything. A table is unbounded and spans frames, so a bare
 * request must not be able to cost twenty frames of airtime by accident: a caller that wants a
 * table says so.
 *
 * COUNTS ARE SCALARS, and a report emits every scalar BEFORE any entry. A truncated or lost tail
 * then still leaves a reader knowing how big each table was, which is the more useful half. A
 * caller asking only for a table's entries gets no count and that is its own choice to make.
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_STATUS_SCOPE_NODE                 0x01 /* the node's scalars, counts included             */
#define IOTDATA_NODE_STATUS_SCOPE_MESH                 0x02 /* the mesh's scalars, counts included             */
#define IOTDATA_NODE_STATUS_SCOPE_PEERS                0x04 /* the node peers table's entries                  */
#define IOTDATA_NODE_STATUS_SCOPE_FILTERS              0x08 /* the node filters table's entries                */
#define IOTDATA_NODE_STATUS_SCOPE_MESH_PEERS           0x10 /* the nesg peers table's entries                  */
#define IOTDATA_NODE_STATUS_SCOPE_CONTENT              0x20 /* the content table's entries                     */
#define IOTDATA_NODE_STATUS_SCOPE_DEFAULT              (IOTDATA_NODE_STATUS_SCOPE_NODE | IOTDATA_NODE_STATUS_SCOPE_MESH)

/* WHAT CHANGED, which is STATUS's `specific` vocabulary -- the second narrowing a reporting rule
 * composes with its scope (see SETTINGS). A scope says WHICH PART of the status; this says which
 * FACT in it moved, and it exists because "report STATUS when it changes" is not a sentence anybody
 * means: a status changes continuously -- an uptime, a heap figure, a packet count -- and a rule
 * that fired on all of it would be a cadence with extra steps.
 *
 * SO AN ON_CHANGE RULE FOR STATUS NAMES ITS FACT, and only a node that can tell when that fact
 * moved may notify. The first of them is the one worth having unprompted: whether this node can
 * persist its state at all, which is a HEALTH THRESHOLD -- NONE/OK/OVERSIZE/FAILING -- and which
 * nothing used to read until it had already lost something. The others will arrive as modules gain
 * the ability to notice; the numbers are a bitmask so a rule can ask for several. */
#define IOTDATA_NODE_STATUS_SPECIFIC_PERSIST           0x0001 /* the persistence health crossed a level */

/* CONFIG's scope, which is one bit and travels the same two ways every scope does: in a REQUEST,
 * selecting what to answer with, and in a RULE, selecting what an unprompted report carries.
 *
 * IT WAS DEFINED TWICE OUTSIDE THE PROTOCOL -- once in iotdata_node_runtime.h and once again as
 * `NODE_CONFIG_SCOPE_WRITTEN` in relay_node.h -- which is the same fault the audit records as S1
 * about the peers tables: a wire value living in the implementations that happen to use it, where
 * two of them can part company and the header that defines the wire says nothing. A scope is part
 * of a subject's vocabulary, so it belongs here with STATUS's. */
#define IOTDATA_NODE_CONFIG_SCOPE_ALL                  0x00 /* the whole table (the default)   */
#define IOTDATA_NODE_CONFIG_SCOPE_WRITTEN              0x01 /* only the rows the last write named */

/* --- 0x00..0x3F  any node -------------------------------------------------------------------- */

#define IOTDATA_NODE_STATUS_UPTIME_S                   0x00 /* u32 seconds, this session                       */
#define IOTDATA_NODE_STATUS_LIFETIME_S                 0x01 /* u32 seconds, cumulative across boots            */
#define IOTDATA_NODE_STATUS_RESTARTS                   0x02 /* u16 boots                                       */
#define IOTDATA_NODE_STATUS_REASON                     0x03 /* u8, IOTDATA_NODE_REASON_*                       */
#define IOTDATA_NODE_STATUS_TEMPERATURE_C              0x04 /* i8 degrees C                                    */
#define IOTDATA_NODE_STATUS_SUPPLY_MV                  0x05 /* u16 millivolts                                  */
#define IOTDATA_NODE_STATUS_HEAP_FREE_BYTES            0x06 /* u32 bytes free now                              */
#define IOTDATA_NODE_STATUS_HEAP_MIN_BYTES             0x07 /* u32 bytes, lowest free seen                     */
#define IOTDATA_NODE_STATUS_ACTIVE_S                   0x08 /* u32 seconds awake this session (vs asleep)      */

#define IOTDATA_NODE_STATUS_STATIONS_COUNT             0x09 /* u8 rows in the whole table                      */
#define IOTDATA_NODE_STATUS_STATIONS_ENTRY             0x0A /* one row, repeated -- see below                  */
#define IOTDATA_NODE_STATUS_FILTERS_COUNT              0x0B /* u8 rows in the whole table                      */
#define IOTDATA_NODE_STATUS_FILTERS_ENTRY              0x0C /* one row, repeated -- see below                  */
#define IOTDATA_NODE_STATUS_CONTENT_COUNT              0x0D /* u8 rows in the whole table                      */
#define IOTDATA_NODE_STATUS_CONTENT_ENTRY              0x0E /* one row, repeated -- see below                  */

#define IOTDATA_NODE_STATUS_IMAGE                      0x0F /* u8 [slot:4][state:4] -- see IMAGE below         */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_UNKNOWN        0x0  /* no opinion: not slotted, or unreadable           */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_VALID          0x1  /* confirmed; this is the image to keep             */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_PENDING        0x2  /* ON PROBATION: booted, not yet confirmed          */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_NEW            0x3  /* selected for next boot, never run                */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_INVALID        0x4  /* marked bad; rolled back from                     */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_ABORTED        0x5  /* probation ended without a verdict                */
#define IOTDATA_NODE_STATUS_IMAGE_SLOT_FACTORY         0xE
#define IOTDATA_NODE_STATUS_IMAGE_SLOT_UNKNOWN         0xF

/* DOES THIS NODE RETAIN ANYTHING ACROSS A RESTART, and is it still managing to?
 *
 * The node state block is where a station id, a sequence number and a settings table live, and a
 * store that cannot write is not a thing a node can notice on its own behalf: the write path
 * refuses a partial image -- correctly -- counts the refusal, and returns a false that means
 * "nothing dirty" and "too soon" as well. So the refusal has to be REPORTED, and this is the key
 * that does it.
 *
 * NOT the same question as VERSION's CONFIG_PERSIST capability, and the near-name is deliberate:
 * that one says "this node CAN retain its application config", which is what it IS. This says "its
 * retention is working", which is how it is DOING. Capability in VERSION, health in STATUS, as
 * everywhere else.
 *
 * OVERSIZE is the one worth having: the blocks a node registered do not fit its compiled ceiling,
 * so it will never persist anything, and that is knowable at startup rather than after the first
 * loss. A simulator carrying eight stations' settings against a 512-byte ceiling spent its life
 * here and said nothing. */
#define IOTDATA_NODE_STATUS_PERSIST                    0x10 /* u8, IOTDATA_NODE_STATUS_PERSIST_*               */
#define IOTDATA_NODE_STATUS_PERSIST_NONE               0x00 /* no store: it retains nothing, by design         */
#define IOTDATA_NODE_STATUS_PERSIST_OK                 0x01 /* a store, and it fits, and writes are landing    */
#define IOTDATA_NODE_STATUS_PERSIST_OVERSIZE           0x02 /* the blocks exceed the ceiling: NEVER persists   */
#define IOTDATA_NODE_STATUS_PERSIST_FAILING            0x03 /* it fits, but a write was refused anyway         */
#define IOTDATA_NODE_STATUS_IMAGE_PACK(slot, state)    ((uint8_t)((((uint8_t)(slot) & 0x0Fu) << 4) | ((uint8_t)(state) & 0x0Fu)))
#define IOTDATA_NODE_STATUS_IMAGE_SLOT_OF(v)           ((uint8_t)(((uint8_t)(v) >> 4) & 0x0Fu))
#define IOTDATA_NODE_STATUS_IMAGE_STATE_OF(v)          ((uint8_t)((uint8_t)(v) & 0x0Fu))

/* --- 0x40..0x7F  the mesh ---------------------------------------------------------------------
   Was the MANAGE STATUS response. As status keys these compose with the node's own, so one STATUS
   TLV can carry both and a plain sensor simply omits the range. Counters are since boot. */

#define IOTDATA_NODE_STATUS_MESH_STATE                 0x40 /* u8, IOTDATA_NODE_STATUS_MESH_STATE_*            */
#define IOTDATA_NODE_STATUS_MESH_PARENT                0x41 /* u16 station, valid iff state == JOINED          */
#define IOTDATA_NODE_STATUS_MESH_COST                  0x42 /* u8 hops to the gateway (parent cost + 1)        */
#define IOTDATA_NODE_STATUS_MESH_GENERATION            0x43 /* u16 beacon generation of the tree round we're in*/
#define IOTDATA_NODE_STATUS_MESH_PARENT_RSSI_DBM       0x44 /* i8 dBm, last heard from the parent              */
#define IOTDATA_NODE_STATUS_MESH_ACCEPTING             0x45 /* u8 bool, we advertise as a usable parent        */
#define IOTDATA_NODE_STATUS_MESH_BEACON_RX             0x46 /* u32 beacons heard                               */
#define IOTDATA_NODE_STATUS_MESH_BEACON_TX             0x47 /* u32 beacons sent                                */
#define IOTDATA_NODE_STATUS_MESH_PEER_NEW              0x48 /* u32 neighbours discovered                       */
#define IOTDATA_NODE_STATUS_MESH_REPARENT              0x49 /* u32 parent changes (better route found)         */
#define IOTDATA_NODE_STATUS_MESH_FAILOVER              0x4A /* u32 parent changes forced by loss               */
#define IOTDATA_NODE_STATUS_MESH_ORPHAN                0x4B /* u32 times left with no usable parent            */
#define IOTDATA_NODE_STATUS_MESH_RERR_RX               0x4C /* u32 route errors received                       */
#define IOTDATA_NODE_STATUS_MESH_RERR_TX               0x4D /* u32 route errors sent                           */
#define IOTDATA_NODE_STATUS_MESH_FORWARDS              0x4E /* u32 frames relayed on behalf of others          */
#define IOTDATA_NODE_STATUS_MESH_DUPLICATES            0x4F /* u32 frames dropped as already seen              */
#define IOTDATA_NODE_STATUS_MESH_PEERS_COUNT           0x50 /* u8 rows in the whole table                      */
#define IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY           0x51 /* one row, repeated -- see below                  */

/* Mesh join state (STATUS_MESH_STATE). */
#define IOTDATA_NODE_STATUS_MESH_STATE_DETACHED        0x00 /* no parent, not looking yet                      */
#define IOTDATA_NODE_STATUS_MESH_STATE_SEARCHING       0x01 /* listening for a beacon to join                  */
#define IOTDATA_NODE_STATUS_MESH_STATE_JOINED          0x02 /* have a parent and a cost                        */
#define IOTDATA_NODE_STATUS_MESH_STATE_ORPHANED        0x03 /* had a parent, lost it, searching again          */
#define IOTDATA_NODE_STATUS_MESH_STATE_GATEWAY         0x04 /* we ARE the root; cost 0                         */

/*
 * The mesh group's SHAPE, the scope predicate and the encoder are not here: they are how a report
 * is built, which belongs with the rest of the building, in iotdata-platform's
 * iotdata_node_status.h. What stays here is the key space above, and the names of the values a
 * decoder meets (see iotdata_node_tlv_status_reason_str / _mesh_state_str below).
 */

/* -------------------------------------------------------------------------
 * STATUS table entries (the 0x0A, 0x0C, 0x0E and 0x51 keys)
 *
 * One key per table, repeated once per row, each carrying a fixed-width record. Repeated rather
 * than indexed because a kvr is a SEQUENCE, not a map: an index-as-key would make the key mean
 * "position", which is the one thing the reader does not need, and would break the rule that a key
 * names a field.
 *
 * A table rarely fits one frame -- 24 stations at 11 bytes plus kvr overhead is over 300 -- so a
 * report carries as many rows as fit and the rest follow in the next one, the same way
 * DIAGNOSTICS already chunks. The matching COUNT key is the WHOLE table's size, so a reader can
 * tell a short frame from a short table.
 *
 * There is no longer any such thing as "a table TLV". A row's width is declared by its KEY, like
 * every other key's width, so the per-type row_size/is_table machinery that used to exist has
 * gone: a table is simply a repeated STATUS key that happens to carry a record.
 *
 * Records are big-endian and packed by hand rather than being a struct, because a struct's padding
 * is a property of the compiler that happens to be building the node, not of the wire.
 * ----------------------------------------------------------------------- */

/* STATIONS entry, 12 bytes: who this node can hear.
 *   [0:1] u16 station   [2] u8 kind (STATIONS_KIND_*)   [3] u8 variant   [4] i8 rssi dBm
 *   [5:7] u24 age seconds since last heard, saturating  [8:11] u32 frames received         */
#define IOTDATA_NODE_STATUS_STATIONS_ENTRY_SIZE        12
#define IOTDATA_NODE_STATUS_STATIONS_KIND_UNKNOWN      0x00
#define IOTDATA_NODE_STATUS_STATIONS_KIND_GATEWAY      0x01
#define IOTDATA_NODE_STATUS_STATIONS_KIND_RELAY        0x02
#define IOTDATA_NODE_STATUS_STATIONS_KIND_SENSOR       0x03

/* FILTERS entry, 4 bytes: who this node is refusing, and why.
 *   [0:1] u16 station   [2] u8 action (MESH_FILTERS_BLOCK/ALLOW)   [3] u8 source (SCOPE_MANUAL/AUTO) */
#define IOTDATA_NODE_STATUS_FILTERS_ENTRY_SIZE         4

/* MESH_PEERS entry, 12 bytes: who this node could route through.
 *   [0:1] u16 station   [2:3] u16 gateway   [4] u8 cost   [5:6] u16 generation
 *   [7] i8 rssi dBm     [8:10] u24 age seconds, saturating   [11] u8 flags (MESH_PEERS_FLAG_*) */
#define IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY_SIZE      12
#define IOTDATA_NODE_STATUS_MESH_PEERS_FLAG_ACCEPTING  0x01 /* advertises itself as a usable parent  */
#define IOTDATA_NODE_STATUS_MESH_PEERS_FLAG_PARENT     0x02 /* the one we are currently routing via  */

/* CONTENT entry, 13 bytes: what this node holds, and what it is in the middle of.
 *   [0:2] u24 content-id   [3] u8 state (CONTENT_STATE_*)   [4] u8 flags (CONTENT_FLAG_*)
 *   [5:6] u16 chunks held  [7:8] u16 chunks total (0 = no manifest seen)
 *   [9:10] u16 minutes until expiry (0xFFFF indefinite)
 *   [11:12] u16 seconds since last progress, saturating -- what makes a STALL visible, since
 *           FETCHING says a node is trying and only the elapsed time says it is getting nowhere */
#define IOTDATA_NODE_STATUS_CONTENT_ENTRY_SIZE         13
#define IOTDATA_NODE_STATUS_CONTENT_STATE_HOLDING      0x00 /* complete and verified; can serve it   */
#define IOTDATA_NODE_STATUS_CONTENT_STATE_FETCHING     0x01 /* incomplete, actively requesting       */
#define IOTDATA_NODE_STATUS_CONTENT_STATE_CACHING      0x02 /* incomplete, accumulated passively     */
#define IOTDATA_NODE_STATUS_CONTENT_STATE_FAILED       0x03 /* verification failed, or abandoned     */
/* Per CONTENT, not per node: a node may stage one object in RAM and another in its OTA partition.
   Without it, a half-finished transfer that will restart from nothing on the next power cycle is
   indistinguishable from one that will eventually complete. */
#define IOTDATA_NODE_STATUS_CONTENT_FLAG_PERSISTENT    0x01

#define IOTDATA_NODE_STATUS_ENTRY_MAX                  13 /* the widest entry above: a builder's scratch */

/*
 * What a table IS, stated rather than derived.
 *
 * Nothing computes one of these fields from another -- a count key is not "the entry key minus
 * one", it is simply the key named here. The numbering happens to be adjacent today and that is
 * incidental; a table added later can take whatever numbers are free without anything breaking.
 * This one table is what the per-TYPE row_size/is_table machinery used to be.
 */
typedef struct {
    uint8_t count; /* the scalar key carrying the WHOLE table's size */
    uint8_t entry; /* the key carrying one row, repeated             */
    uint8_t width; /* bytes in one row                               */
    uint8_t scope; /* the STATUS_REQUEST bit that asks for the rows  */
} iotdata_node_status_table_t;

#define IOTDATA_NODE_STATUS_TABLE_COUNT 4

/* In report order, which is also the order the entries are emitted in. */
static const iotdata_node_status_table_t iotdata_node_status_tables[IOTDATA_NODE_STATUS_TABLE_COUNT] = {
    { IOTDATA_NODE_STATUS_STATIONS_COUNT, IOTDATA_NODE_STATUS_STATIONS_ENTRY, IOTDATA_NODE_STATUS_STATIONS_ENTRY_SIZE, IOTDATA_NODE_STATUS_SCOPE_PEERS },
    { IOTDATA_NODE_STATUS_FILTERS_COUNT, IOTDATA_NODE_STATUS_FILTERS_ENTRY, IOTDATA_NODE_STATUS_FILTERS_ENTRY_SIZE, IOTDATA_NODE_STATUS_SCOPE_FILTERS },
    { IOTDATA_NODE_STATUS_MESH_PEERS_COUNT, IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY, IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY_SIZE, IOTDATA_NODE_STATUS_SCOPE_MESH_PEERS },
    { IOTDATA_NODE_STATUS_CONTENT_COUNT, IOTDATA_NODE_STATUS_CONTENT_ENTRY, IOTDATA_NODE_STATUS_CONTENT_ENTRY_SIZE, IOTDATA_NODE_STATUS_SCOPE_CONTENT },
};

/* The table an ENTRY key belongs to, or NULL if that key carries no rows. */
static inline const iotdata_node_status_table_t *iotdata_node_status_table_of(const uint8_t entry_key) {
    for (size_t i = 0; i < IOTDATA_NODE_STATUS_TABLE_COUNT; i++)
        if (iotdata_node_status_tables[i].entry == entry_key)
            return &iotdata_node_status_tables[i];
    return NULL;
}

/* The width of a table's entry, or 0 if that key is not a table entry at all. */
static inline uint8_t iotdata_node_status_entry_size(const uint8_t entry_key) {
    const iotdata_node_status_table_t *const t = iotdata_node_status_table_of(entry_key);
    return (t != NULL) ? t->width : 0u;
}

static inline void iotdata_node_entry_put_u8(uint8_t *const row, const size_t at, const uint8_t v) {
    row[at] = v;
}
static inline void iotdata_node_entry_put_u16(uint8_t *const row, const size_t at, const uint16_t v) {
    row[at] = (uint8_t)(v >> 8);
    row[at + 1] = (uint8_t)v;
}
static inline uint16_t iotdata_node_entry_get_u16(const uint8_t *const row, const size_t at) {
    return (uint16_t)(((uint16_t)row[at] << 8) | row[at + 1]);
}
static inline void iotdata_node_entry_put_u24(uint8_t *const row, const size_t at, const uint32_t v) {
    row[at] = (uint8_t)(v >> 16);
    row[at + 1] = (uint8_t)(v >> 8);
    row[at + 2] = (uint8_t)v;
}
static inline uint32_t iotdata_node_entry_get_u24(const uint8_t *const row, const size_t at) {
    return ((uint32_t)row[at] << 16) | ((uint32_t)row[at + 1] << 8) | (uint32_t)row[at + 2];
}
static inline void iotdata_node_entry_put_u32(uint8_t *const row, const size_t at, const uint32_t v) {
    row[at] = (uint8_t)(v >> 24);
    row[at + 1] = (uint8_t)(v >> 16);
    row[at + 2] = (uint8_t)(v >> 8);
    row[at + 3] = (uint8_t)v;
}
static inline uint32_t iotdata_node_entry_get_u32(const uint8_t *const row, const size_t at) {
    return ((uint32_t)row[at] << 24) | ((uint32_t)row[at + 1] << 16) | ((uint32_t)row[at + 2] << 8) | (uint32_t)row[at + 3];
}
static inline void iotdata_node_entry_put_u64(uint8_t *const row, const size_t at, const uint64_t v) {
    for (size_t i = 0; i < 8u; i++)
        row[at + i] = (uint8_t)(v >> (8u * (7u - i)));
}
static inline uint64_t iotdata_node_entry_get_u64(const uint8_t *const row, const size_t at) {
    uint64_t v = 0;
    for (size_t i = 0; i < 8u; i++)
        v = (v << 8) | (uint64_t)row[at + i];
    return v;
}

/* AN AGE IS A u24 OF SECONDS wherever a row carries one, and every writer goes through this so the
   saturation is decided once. It was 16 bits, which reads 18.2 hours and then wraps -- a node dark
   for a day reported as minutes old, which is worse than saying nothing. Three bytes carry 194
   days at one-second resolution: enough that the ceiling is reached only by something nobody is
   still waiting for, and fine enough to see a beacon running late against a 60s cadence. Seconds
   rather than minutes for that last reason: a peer table whose unit is the beacon interval cannot
   show lateness at all. */
#define IOTDATA_NODE_ENTRY_AGE_S_MAX 0xFFFFFFu
static inline void iotdata_node_entry_put_age_s(uint8_t *const row, const size_t at, const uint32_t age_s) {
    iotdata_node_entry_put_u24(row, at, age_s > IOTDATA_NODE_ENTRY_AGE_S_MAX ? IOTDATA_NODE_ENTRY_AGE_S_MAX : age_s);
}

/* Reset reasons (STATUS_REASON). A node maps its platform's reason onto these. */
#define IOTDATA_NODE_REASON_UNKNOWN       0x00
#define IOTDATA_NODE_REASON_POWER_ON      0x01
#define IOTDATA_NODE_REASON_SOFTWARE      0x02
#define IOTDATA_NODE_REASON_WATCHDOG      0x03
#define IOTDATA_NODE_REASON_BROWNOUT      0x04
#define IOTDATA_NODE_REASON_PANIC         0x05
#define IOTDATA_NODE_REASON_DEEPSLEEP     0x06
#define IOTDATA_NODE_REASON_EXTERNAL      0x07
#define IOTDATA_NODE_REASON_OTA           0x08

/* -------------------------------------------------------------------------
 * CONFIG keys (0x05) -- the system half is RESERVED and EMPTY
 *
 * PROTOCOL CONFIGURATION IS A CONTROL ACTION; APPLICATION CONFIGURATION IS CONFIG. The line is not
 * "node protocol versus the rest" -- a station id is BASE protocol and still lands on the control
 * side. What unites the control side is that it configures the PROTOCOL'S OWN behaviour; what
 * unites this type is that it configures the thing the device is FOR: a sample interval, a
 * threshold, a calibration coefficient.
 *
 * So everything that used to be here has gone. PERIOD_<type> and STARTUP were reporting cadence,
 * which is protocol behaviour, and they are now one REPORT key per subject in SETTINGS, carrying
 * that subject's rule list -- one mechanism that serves a PROPRIETARY type as readily as a system
 * one, which a per-type CONFIG key never could. (This said `control(<subject>, set-trigger)` for a
 * generation after that action stopped existing, forty lines above the SETTINGS section that said
 * so -- the protocol's own statement of itself, disagreeing with itself.)
 *
 * The system half (0x00..0x7F) is kept RESERVED rather than abolished. Nothing occupies it today
 * and a device puts its own settings in the proprietary half like any other proprietary key -- but
 * if an application setting ever proves universal enough to standardise, its number must not
 * already be in use across a fleet, or standardising it becomes a breaking change rather than an
 * addition. 128 keys is more than any device here plausibly needs.
 *
 * A node with nothing application-shaped to configure answers a CONFIG request with an EMPTY kvr,
 * which is an answer and not a refusal.
 * ----------------------------------------------------------------------- */

/* -------------------------------------------------------------------------
 * SETTINGS keys (0x09) -- the PROTOCOL's own values, read and written
 *
 * THREE TYPES CARRY THREE DIFFERENT THINGS, and keeping them apart is what makes each simple:
 *
 *   SETTINGS  values that configure the PROTOCOL       station id, reporting, receive schedule
 *   CONFIG    values that configure the DEVICE         sample interval, thresholds, calibration
 *   CONTROL   verbs                                    reboot, reset, dump, update a table
 *
 * A write is not a verb. `set-station` and `set-trigger` were CONTROL actions that assigned a
 * value, which left them with no defined answer -- a rejected or clamped write looked exactly like
 * a successful one. As keys of a MUTABLE type they inherit the rule that already governs CONFIG: a
 * qualified request assigns and then returns WHAT IS NOW TRUE, so a manager compares what came back
 * with what it sent and needs no per-value error channel to see what happened.
 *
 * Reading matters as much as writing. Under the action form, seeing a node's whole schedule meant
 * one round trip per subject; here it is one request.
 *
 * SETTINGS MUST PERSIST across a power cycle, whether or not the device persists any application
 * configuration of its own -- a node whose station id cannot be changed and retained cannot be
 * commissioned in the field. The store is the node state block (iotdata_node_state.h), NOT the
 * config system, and a write FLUSHES rather than deferring: write-behind would make the response a
 * promise rather than a fact, and a power cut in between would leave the node disagreeing with what
 * it just told a manager.
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_SETTINGS_STATION     0x00 /* u16. MUST persist: this is commissioning.        */
#define IOTDATA_NODE_SETTINGS_REPORT      0x01 /* repeated, one per subject -- see below           */
#define IOTDATA_NODE_SETTINGS_TOTAL       0x02 /* u8 completeness marker -- see below              */

/*
 * A REPORT entry is ONE SUBJECT AND ITS RULES, and a rule is a complete statement rather than a
 * field of a shared row:
 *
 *   [0]     u8   subject -- a TLV type, or a proprietary one
 *   [1..]        rules, each SEVEN bytes, as many as the record holds
 *
 * and a rule is
 *
 *   [0]     u8   trigger   -- ONE IOTDATA_NODE_TRIGGER_*, not a mask (seven bytes in all)
 *   [1:2]   u16  period    -- MINUTES. ON_PERIOD: the cadence. ON_CHANGE: the floor between two
 *                             emissions. AT_STARTUP: unused.
 *   [3:4]   u16  scope     -- which PART of the subject this emission covers. The subject owns the
 *                             vocabulary: STATUS's group bitmask, CONTENT's manifests-or-items,
 *                             RECEIVE's window length in SECONDS.
 *   [5:6]   u16  specific  -- a second narrowing WITHIN that, and again the subject's own: a kind
 *                             of content, a set of events, a level, a threshold. It is called
 *                             `specific` because it claims nothing else -- the only thing true of
 *                             every subject's use of it is that the subject defines it.
 *
 * NO RULE COUNT, because a kvr record carries its own length: the rules are `(len - 1) / 7` where
 * none of them is NONE. The same derivation CONTENT's RANGES makes.
 *
 * A RULE IS SEVEN BYTES EXCEPT A `NONE` RULE, WHICH IS ONE. With no trigger to qualify, the other
 * seven say nothing, and a byte that says nothing has not earned its place on this radio. So a
 * reader steps 1 on NONE and 8 otherwise -- which buys the tight erase (a subject with no rules is
 * `len == 1`), lets a sender skip compacting an array with a hole in it, and leaves OMISSION free
 * to keep its own distinct meaning:
 *
 *   subject ABSENT from a write     not mentioned: leave this subject's rules alone
 *   subject PRESENT with no rules   assign: this subject now has none
 *
 * which a type that ASSIGNS STATE, with no add or remove verb, has to be able to tell apart. The
 * same shape CONFIG already has, where a write names rows and the answer is just those rows.
 *
 * MINUTES, NOT SECONDS, for every period. This is an LPWAN: everything is budgeted in longer
 * cycles, so sixteen bits of minutes is the right trade against sixteen of seconds (which cannot
 * express a fortnight) and against twenty-four or thirty-two (which buy a fidelity nothing on this
 * radio can use). The receive WINDOW stays in seconds, for the reason RECEIVE's own DELAY_S states:
 * a span that small has to resolve finely, and it is a different kind of quantity from a cadence.
 *
 * The subject is inside the VALUE and the key repeats, rather than there being a key per subject.
 * That is what lets a PROPRIETARY type be scheduled at all: a per-subject key would have to be
 * allocated by the vendor and would be unknown to the library, so one implementation could not
 * serve both halves of the space. It is the same shape STATUS's table entries and VARIANT's
 * definitions take, for the same reason -- and `scope` and `specific` are what give such a type
 * somewhere to put its own narrowing, with nothing to register and no change here.
 *
 * TOTAL is a COMPLETENESS MARKER, not a count. How many records are in one TLV is derivable, so a
 * count of them says nothing; what a reader cannot derive is whether it has them all. So the value
 * is the number of subject records in the WHOLE answer, however many TLVs or frames it takes, and
 * it is repeated in EVERY one of them -- a total carried only in the first fragment cannot report
 * the loss of the first fragment. That is lighter than PARTIAL and sufficient here because each
 * record names its own subject: a reader needs no cursor and no ordering, only a way to know when
 * it is done.
 */
/* SEVEN ON THE WIRE: a trigger byte and three u16. In RAM the same rule is EIGHT, because the
   trigger is followed by a pad byte to align the first u16 -- and conflating the two is a mistake
   that parses by luck for a single rule and then misreads every list of two. The wire number is
   the one that belongs in a protocol header; sizeof() is the other one and says so itself. */
#define IOTDATA_NODE_SETTINGS_RULE_SIZE   7 /* a rule, except NONE, which is 1 */
#define IOTDATA_NODE_SETTINGS_REPORT_HEAD 1 /* the subject byte, before the rules */

/* ONE TRIGGER PER RULE, so this is an ENUM and not a bitmask -- which is what makes a u8 enough.
   As a per-subject mask it had to be u16: under the system/proprietary rule a u8 yields exactly
   four system bits and these four would have filled it on the day it shipped. As one-per-rule there
   are 0x00..0x7F to grow into and 0x80 up for the implementer, which never fills. A subject that
   reports at startup AND on a period is two rules, and says more that way, because the two can
   carry different scopes. */
#define IOTDATA_NODE_TRIGGER_NONE         0x00 /* no rule here. On the wire, a one-byte rule.      */
#define IOTDATA_NODE_TRIGGER_AT_STARTUP   0x01 /* once, at boot; `period` unused                   */
#define IOTDATA_NODE_TRIGGER_ON_PERIOD    0x02 /* on a cadence; `period` says how often            */
#define IOTDATA_NODE_TRIGGER_ON_CHANGE    0x03 /* a value that was X is now Y; `period` is a floor */
#define IOTDATA_NODE_TRIGGER_ON_EVENT     0x04 /* something happened; `specific` says which        */
#define IOTDATA_NODE_TRIGGER_PROPRIETARY  0x80 /* 0x80 and up is the implementer's                 */

/* =======================================================================================
 * THE TWO TABLES, which are here because this is where the vocabularies are DEFINED.
 *
 * A reporting rule has four fields and three of them are vocabularies: the trigger, which is this
 * protocol's, and `scope` and `specific`, which belong to the SUBJECT. Scattered across the
 * subjects they describe, nobody can review them; so they are written out once, here, beside the
 * constants. If a table below disagrees with the code under it, the code is wrong -- this is the
 * normative statement and the test documents in iotdata-testing say only what is TESTED.
 *
 * ---------------------------------------------------------------------------------------
 * TABLE 1: THE TRIGGERS -- what each means, who drives it, and what is missing
 *
 *   trigger      period means      driven by                      state
 *   -----------  ----------------  -----------------------------  -----------------------------
 *   AT_STARTUP   (unused)          the SCHEDULER, once per cold   WORKS. Spread across
 *                                  boot, offset into the startup  STARTUP_BACKOFF_MS so a fleet
 *                                  window                         does not announce in one second
 *   ON_PERIOD    the cadence       the SCHEDULER, from its own     WORKS. First one carries this
 *                                  continuous clock                node's phase, and keeps it
 *   ON_CHANGE    a FLOOR between   the MODULE: it alone knows      WORKS where a module notifies.
 *                two emissions     something changed, and tells    See table 2 for which do.
 *                                  schedule_changed()
 *   ON_EVENT     a FLOOR           the MODULE, via                 GAP: nothing in the tree
 *                                  schedule_event()                notifies one yet. The scheduler
 *                                                                  half is built and tested; no
 *                                                                  subject has enumerated its
 *                                                                  events. First candidate is
 *                                                                  DIAGNOSTICS -- a record was
 *                                                                  written -- which needs the
 *                                                                  recorder able to notify.
 *   PROPRIETARY  the implementer's the implementer's               NOT SCHEDULED by this code: a
 *                                                                  trigger from a newer manager is
 *                                                                  not ours to interpret, so it is
 *                                                                  stored, reported back, and
 *                                                                  never fired.
 *
 * EVERY TRIGGER IS AVAILABLE TO EVERY SUBJECT, and that is deliberate rather than tidy. Several
 * combinations are meaningless today -- CONTROL on a period says a thing that does not change --
 * but the mechanism is generic and refusing a rule because this author could not imagine a use is
 * how a protocol acquires a special case it cannot remove. The worked case for the apparently
 * useless one: a sensor HOT-PLUGGED with a new device changes its own control inventory, and then
 * CONTROL on-change is exactly right. What a subject needs is a NOTIFIER, not permission.
 *
 * ---------------------------------------------------------------------------------------
 * TABLE 2: PER SUBJECT -- the scope and specific vocabularies, and what is seeded
 *
 * `seeded` is what iotdata_node_settings_defaults() installs. Anything not seeded can still be set
 * by a manager; the column says what a node does out of the box, not what it permits.
 *
 *   subject      scope                        specific                    seeded
 *   -----------  ---------------------------  --------------------------  ----------------------
 *   RECEIVE      the WINDOW LENGTH, SECONDS   -- none defined             on-period:360m/5
 *   0x00         -- a MAGNITUDE, not a mask,  (a class of traffic the     (and the report REFUSES:
 *                and the one scope that is    window admits is the        no builder anywhere --
 *                not a selector               obvious candidate)         H1)
 *   VERSION      -- none defined              -- none defined             at-startup
 *   0x01         (an identity has no parts)
 *   VARIANT      VARIANT_WANT_ENTRY |         -- none defined             at-startup
 *   0x02         VARIANT_WANT_NAMES
 *   CONTROL      -- none defined              -- none defined             (nothing)
 *   0x03         (an inventory has no parts)  (see TABLE 1 on hot-plug)
 *   STATUS       STATUS_SCOPE_* bitmask:      STATUS_SPECIFIC_PERSIST:    on-period:360m,
 *   0x04         NODE|MESH|PEERS|FILTERS|     the persistence health      on-change:1m
 *                MESH_PEERS|CONTENT           crossed a level. A STATUS   /NODE/PERSIST
 *                                             on-change rule MUST name
 *                                             a fact: a status changes
 *                                             continuously and a rule
 *                                             on all of it is a cadence
 *                                             with extra steps.
 *   CONFIG       CONFIG_SCOPE_ALL |           -- none defined             on-change:0m/WRITTEN
 *   0x05         CONFIG_SCOPE_WRITTEN         (a row id would be a        (the rows that moved,
 *                                             natural one)                not the whole table)
 *   DIAGNOSTICS  a SEVERITY FLOOR             a CATEGORY or SOURCE        (nothing)
 *   0x06         -- "errors and worse" is     -- which subsystem or
 *                which PART of the record     sensor produced it, which
 *                stream, so it is the scope   is a kind WITHIN that
 *                [NOT DEFINED YET]            [NOT DEFINED YET]
 *   CONTENT      manifests | items -- and     a KIND: OTA, coredump,      (nothing: H2)
 *   0x07         the distinction matters,     snapshot, thumbnail
 *                because HOLDING content is   [NOT DEFINED YET]
 *                not OFFERING it
 *                [NOT DEFINED YET]
 *   DISCRIM.     n/a -- not reportable        n/a                         n/a
 *   0x08
 *   SETTINGS     STATION | REPORT (the        -- none defined             on-change:0m
 *   0x09         selection a read may name)
 *
 *   0x20..0x3E   the implementer's            the implementer's           n/a
 *   vendor       -- and this is what the two escape hatches are FOR. A vendor subject gets a
 *                persisted rule table, four triggers, rate limiting, coalescing and paging for the
 *                price of a builder, a dirty flag and one notify call, with nothing to register in
 *                this header. If that is not true of it, the MECHANISM is wrong, not the subject.
 *
 * FIVE VOCABULARIES ARE NOT DEFINED YET and are marked so rather than left blank, because an
 * undefined vocabulary and an empty one are different: a subject with no scope is one where the
 * question does not arise (an identity has no parts), and a subject marked NOT DEFINED YET is one
 * where it does and nobody has answered it.
 * ======================================================================================= */

static inline const char *iotdata_node_trigger_str(const uint8_t trigger) {
    switch (trigger) {
    case IOTDATA_NODE_TRIGGER_NONE:
        return "none";
    case IOTDATA_NODE_TRIGGER_AT_STARTUP:
        return "at-startup";
    case IOTDATA_NODE_TRIGGER_ON_PERIOD:
        return "on-period";
    case IOTDATA_NODE_TRIGGER_ON_CHANGE:
        return "on-change";
    case IOTDATA_NODE_TRIGGER_ON_EVENT:
        return "on-event";
    default:
        return (trigger >= IOTDATA_NODE_TRIGGER_PROPRIETARY) ? "proprietary" : "unknown";
    }
}

/* THE INVERSE OF THE NAME, from the same list, so a trigger added above is addressable by text
   without anyone remembering to say so twice. Returns the trigger, or NONE for a word that is not
   one -- which is a refusal, since NONE is not a trigger anybody writes.
   Spelling is forgiving in exactly the way every other name in this tree is: case does not matter
   and '-' and '_' are the same character. */
static inline uint8_t iotdata_node_trigger_from_str(const char *const want) {
    if (want == NULL)
        return IOTDATA_NODE_TRIGGER_NONE;
    for (uint8_t t = IOTDATA_NODE_TRIGGER_AT_STARTUP; t <= IOTDATA_NODE_TRIGGER_ON_EVENT; t++) {
        const char *a = iotdata_node_trigger_str(t), *b = want;
        while (*a != '\0' && *b != '\0' && (((*a | 0x20) == (*b | 0x20)) || ((*a == '-' || *a == '_') && (*b == '-' || *b == '_'))))
            a++, b++;
        if (*a == '\0' && *b == '\0')
            return t;
    }
    return IOTDATA_NODE_TRIGGER_NONE;
}

/* A node MUST NOT count a monotonically-varying value -- an uptime, a lifetime, a counter -- as a
   change for the purposes of ON_CHANGE. A rule is per subject and cannot say "watch this key", so
   the discrimination is an obligation on the emitter: wire ON_CHANGE to a continuously varying
   report and it becomes a flood rather than a notification. */

static inline void iotdata_node_settings_put_u16(uint8_t *const b, const size_t at, const uint16_t v) {
    b[at] = (uint8_t)(v >> 8);
    b[at + 1u] = (uint8_t)v;
}
static inline uint16_t iotdata_node_settings_get_u16(const uint8_t *const b, const size_t at) {
    return (uint16_t)(((uint16_t)b[at] << 8) | b[at + 1u]);
}

/* -------------------------------------------------------------------------
 * DIAGNOSTICS keys (0x06)
 *
 * TYPE says what the accompanying DATA is (which record set, or which slice of it); DATA carries
 * the records themselves. A node emits as many of these as it chooses per packet -- one record or
 * several -- and splits across packets however suits it.
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_DIAGNOSTICS_TYPE 0x00 /* u8, IOTDATA_NODE_DIAG_* -- what DATA holds        */
#define IOTDATA_NODE_DIAGNOSTICS_DATA 0x01 /* bytes: the records (blackbox CSV lines)           */

#define IOTDATA_NODE_DIAG_BLACKBOX    0x00 /* blackbox records, CSV as stored                      */

/* -------------------------------------------------------------------------
 * CONTENT keys (0x07)
 * ----------------------------------------------------------------------- */

/* CONTENT is NOT a kvr and has no keys. It is packed positional behind a 32-bit header carrying a
   sub-kind, a tag and a content-id -- see iotdata-specs/NOTES_CONTENT.md §5. The FIRMWARE/USERDATA
   keys that used to live here described a design that the sub-kinds replaced outright. */

/* -------------------------------------------------------------------------
 * Naming and widths
 *
 * Values are binary, so a decoder needs these to render a system TLV meaningfully (JSON, a status
 * line, a console dump). A proprietary key has no name here and is shown as hex -- honest, rather
 * than guessed at.
 * ----------------------------------------------------------------------- */

/* Expected value width in bytes; 0 means variable (string or opaque bytes). */
#define IOTDATA_NODE_WIDTH_VARIABLE   0

typedef struct {
    uint8_t key;
    uint8_t width;
    const char *name;
} iotdata_node_keydef_t;

static const iotdata_node_keydef_t iotdata_node_tlv_keys_receive[] = {
    { IOTDATA_NODE_RECEIVE_DURATION_S, 2, "duration-s" },
    { IOTDATA_NODE_RECEIVE_TYPES, 4, "types" },
    { IOTDATA_NODE_RECEIVE_DELAY_S, 4, "delay-s" },
};

static const iotdata_node_keydef_t iotdata_node_tlv_keys_version[] = {
    { IOTDATA_NODE_VERSION_HARDWARE, IOTDATA_NODE_WIDTH_VARIABLE, "hardware" }, { IOTDATA_NODE_VERSION_FIRMWARE, IOTDATA_NODE_WIDTH_VARIABLE, "firmware" },         { IOTDATA_NODE_VERSION_SOFTWARE, IOTDATA_NODE_WIDTH_VARIABLE, "software" },
    { IOTDATA_NODE_VERSION_SERIAL, IOTDATA_NODE_WIDTH_VARIABLE, "serial" },     { IOTDATA_NODE_VERSION_CAPABILITIES, IOTDATA_NODE_WIDTH_VARIABLE, "capabilities" }, { IOTDATA_NODE_VERSION_IMAGE, IOTDATA_NODE_VERSION_IMAGE_BYTES, "image" },
};

/* One key per variant number, so this table is the variant space itself rather than a set of named
   fields. 15 is absent: it is the mesh variant and carries no telemetry. */
static const iotdata_node_keydef_t iotdata_node_tlv_keys_variant[] = {
    { IOTDATA_NODE_VARIANT_ENTRY, IOTDATA_NODE_WIDTH_VARIABLE, "variant" },
    { IOTDATA_NODE_VARIANT_NAMES, IOTDATA_NODE_WIDTH_VARIABLE, "names" },
};

static const iotdata_node_keydef_t iotdata_node_tlv_keys_control[] = {
    { IOTDATA_NODE_CONTROL_REQUEST, IOTDATA_NODE_WIDTH_VARIABLE, "request" },
    { IOTDATA_NODE_CONTROL_CONTROL, IOTDATA_NODE_WIDTH_VARIABLE, "control" },
};

static const iotdata_node_keydef_t iotdata_node_tlv_keys_status[] = {
    { IOTDATA_NODE_STATUS_UPTIME_S, 4, "uptime_secs" },
    { IOTDATA_NODE_STATUS_LIFETIME_S, 4, "lifetime_secs" },
    { IOTDATA_NODE_STATUS_RESTARTS, 2, "restarts" },
    { IOTDATA_NODE_STATUS_REASON, 1, "reason" },
    { IOTDATA_NODE_STATUS_TEMPERATURE_C, 1, "temperature_c" },
    { IOTDATA_NODE_STATUS_SUPPLY_MV, 2, "supply_mv" },
    { IOTDATA_NODE_STATUS_HEAP_FREE_BYTES, 4, "heap_free_bytes" },
    { IOTDATA_NODE_STATUS_HEAP_MIN_BYTES, 4, "heap_min_bytes" },
    { IOTDATA_NODE_STATUS_ACTIVE_S, 4, "active_secs" },
    { IOTDATA_NODE_STATUS_STATIONS_COUNT, 1, "stations_count" },
    { IOTDATA_NODE_STATUS_STATIONS_ENTRY, IOTDATA_NODE_STATUS_STATIONS_ENTRY_SIZE, "station" },
    { IOTDATA_NODE_STATUS_FILTERS_COUNT, 1, "filters_count" },
    { IOTDATA_NODE_STATUS_FILTERS_ENTRY, IOTDATA_NODE_STATUS_FILTERS_ENTRY_SIZE, "filter" },
    { IOTDATA_NODE_STATUS_CONTENT_COUNT, 1, "content_count" },
    { IOTDATA_NODE_STATUS_CONTENT_ENTRY, IOTDATA_NODE_STATUS_CONTENT_ENTRY_SIZE, "content" },
    { IOTDATA_NODE_STATUS_IMAGE, 1, "image" },
    /* ADDED WITH THE KEY AND NOT AFTER IT. This row was missed when PERSIST was defined, and the
       key then existed on the wire with no name: the relay's own suite caught it the moment a
       builder actually emitted one ("every key is a known one"), and until then no reader could
       have named it either. A key without a keydef is a key nothing can render. */
    { IOTDATA_NODE_STATUS_PERSIST, 1, "persist" },
    /* the mesh (0x40..0x7F) -- absent on a node that does not run one */
    { IOTDATA_NODE_STATUS_MESH_STATE, 1, "mesh_state" },
    { IOTDATA_NODE_STATUS_MESH_PARENT, 2, "mesh_parent" },
    { IOTDATA_NODE_STATUS_MESH_COST, 1, "mesh_cost" },
    { IOTDATA_NODE_STATUS_MESH_GENERATION, 2, "mesh_generation" },
    { IOTDATA_NODE_STATUS_MESH_PARENT_RSSI_DBM, 1, "mesh_parent_rssi_dbm" },
    { IOTDATA_NODE_STATUS_MESH_ACCEPTING, 1, "mesh_accepting" },
    { IOTDATA_NODE_STATUS_MESH_BEACON_RX, 4, "mesh_beacon_rx" },
    { IOTDATA_NODE_STATUS_MESH_BEACON_TX, 4, "mesh_beacon_tx" },
    { IOTDATA_NODE_STATUS_MESH_PEER_NEW, 4, "mesh_peer_new" },
    { IOTDATA_NODE_STATUS_MESH_REPARENT, 4, "mesh_reparent" },
    { IOTDATA_NODE_STATUS_MESH_FAILOVER, 4, "mesh_failover" },
    { IOTDATA_NODE_STATUS_MESH_ORPHAN, 4, "mesh_orphan" },
    { IOTDATA_NODE_STATUS_MESH_RERR_RX, 4, "mesh_rerr_rx" },
    { IOTDATA_NODE_STATUS_MESH_RERR_TX, 4, "mesh_rerr_tx" },
    { IOTDATA_NODE_STATUS_MESH_FORWARDS, 4, "mesh_forwards" },
    { IOTDATA_NODE_STATUS_MESH_DUPLICATES, 4, "mesh_duplicates" },
    { IOTDATA_NODE_STATUS_MESH_PEERS_COUNT, 1, "mesh_peers_count" },
    { IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY, IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY_SIZE, "mesh_peer" },
};

/* Empty: the system half is reserved and unassigned, and a device's own settings are proprietary
   keys, which a keydef does not name. See the CONFIG key space above. */
static const iotdata_node_keydef_t iotdata_node_tlv_keys_config[] = {
    { 0, 0, NULL },
};

static const iotdata_node_keydef_t iotdata_node_tlv_keys_settings[] = {
    { IOTDATA_NODE_SETTINGS_STATION, 2, "station" },
    /* VARIABLE: a subject and as many rules as it carries, which is the point -- a fixed width
       would have to be the maximum and a subject with one rule would pay for eight. */
    { IOTDATA_NODE_SETTINGS_REPORT, IOTDATA_NODE_WIDTH_VARIABLE, "report" },
    { IOTDATA_NODE_SETTINGS_TOTAL, 1, "total" },
};

static const iotdata_node_keydef_t iotdata_node_tlv_keys_diagnostics[] = {
    { IOTDATA_NODE_DIAGNOSTICS_TYPE, 1, "type" },
    { IOTDATA_NODE_DIAGNOSTICS_DATA, IOTDATA_NODE_WIDTH_VARIABLE, "data" },
};

static inline const char *iotdata_node_tlv_name(const uint8_t type) {
    switch (type) {
    case IOTDATA_NODE_TLV_RECEIVE:
        return "receive";
    case IOTDATA_NODE_TLV_VERSION:
        return "version";
    case IOTDATA_NODE_TLV_VARIANT:
        return "variant";
    case IOTDATA_NODE_TLV_CONTROL:
        return "control";
    case IOTDATA_NODE_TLV_STATUS:
        return "status";
    case IOTDATA_NODE_TLV_CONFIG:
        return "config";
    case IOTDATA_NODE_TLV_DIAGNOSTICS:
        return "diagnostics";
    case IOTDATA_NODE_TLV_CONTENT:
        return "content";
    case IOTDATA_NODE_TLV_DISCRIMINATOR:
        return "discriminator";
    case IOTDATA_NODE_TLV_SETTINGS:
        return "settings";
    case IOTDATA_TLV_TYPE_PARTIAL:
        return "partial";
    default:
        return NULL; /* proprietary or unassigned */
    }
}

static inline int iotdata_node_tlv_from_name(const char *const want) {
    if (want == NULL)
        return -1;
    for (uint8_t t = 0; t < IOTDATA_NODE_TLV_SYSTEM_COUNT; t++) {
        const char *const n = iotdata_node_tlv_name(t);
        if (n == NULL || !iotdata_node_tlv_is_reportable(t))
            continue;
        const char *a = n, *b = want;
        while (*a != '\0' && *b != '\0' && (((*a | 0x20) == (*b | 0x20)) || ((*a == '-' || *a == '_') && (*b == '-' || *b == '_'))))
            a++, b++;
        if (*a == '\0' && *b == '\0')
            return (int)t;
    }
    return -1;
}

static inline const iotdata_node_keydef_t *iotdata_node_tlv_keys(const uint8_t type, size_t *count) {
#define IOTDATA_NODE_KEYS_RET(tbl) \
    do { \
        if (count != NULL) \
            *count = sizeof(tbl) / sizeof((tbl)[0]); \
        return (tbl); \
    } while (0)
    switch (type) {
    case IOTDATA_NODE_TLV_RECEIVE:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_receive);
    case IOTDATA_NODE_TLV_VERSION:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_version);
    case IOTDATA_NODE_TLV_VARIANT:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_variant);
    case IOTDATA_NODE_TLV_CONTROL:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_control);
    case IOTDATA_NODE_TLV_STATUS:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_status);
    case IOTDATA_NODE_TLV_CONFIG:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_config);
    case IOTDATA_NODE_TLV_SETTINGS:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_settings);
    case IOTDATA_NODE_TLV_DIAGNOSTICS:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_diagnostics);
    default:
        if (count != NULL)
            *count = 0;
        return NULL;
    }
#undef IOTDATA_NODE_KEYS_RET
}

static inline const iotdata_node_keydef_t *__iotdata_node_tlv_keydef(const uint8_t type, const uint8_t key) {
    size_t n = 0;
    const iotdata_node_keydef_t *const tbl = iotdata_node_tlv_keys(type, &n);
    for (size_t i = 0; tbl != NULL && i < n; i++)
        if (tbl[i].key == key)
            return &tbl[i];
    return NULL;
}

static inline const char *iotdata_node_tlv_key_name(const uint8_t type, const uint8_t key) {
    const iotdata_node_keydef_t *const d = __iotdata_node_tlv_keydef(type, key);
    return (d != NULL) ? d->name : NULL;
}

static inline uint8_t iotdata_node_tlv_key_width(const uint8_t type, const uint8_t key) {
    const iotdata_node_keydef_t *const d = __iotdata_node_tlv_keydef(type, key);
    return (d != NULL) ? d->width : IOTDATA_NODE_WIDTH_VARIABLE;
}

static inline const char *iotdata_node_tlv_status_reason_str(const uint8_t reason) {
    switch (reason) {
    case IOTDATA_NODE_REASON_POWER_ON:
        return "power_on";
    case IOTDATA_NODE_REASON_SOFTWARE:
        return "software";
    case IOTDATA_NODE_REASON_WATCHDOG:
        return "watchdog";
    case IOTDATA_NODE_REASON_BROWNOUT:
        return "brownout";
    case IOTDATA_NODE_REASON_PANIC:
        return "panic";
    case IOTDATA_NODE_REASON_DEEPSLEEP:
        return "deepsleep";
    case IOTDATA_NODE_REASON_EXTERNAL:
        return "external";
    case IOTDATA_NODE_REASON_OTA:
        return "ota";
    default:
        return "unknown";
    }
}

static inline const char *iotdata_node_tlv_status_persist_str(const uint8_t persist) {
    switch (persist) {
    case IOTDATA_NODE_STATUS_PERSIST_NONE:
        return "none";
    case IOTDATA_NODE_STATUS_PERSIST_OK:
        return "ok";
    case IOTDATA_NODE_STATUS_PERSIST_OVERSIZE:
        return "oversize";
    case IOTDATA_NODE_STATUS_PERSIST_FAILING:
        return "failing";
    default:
        return "unknown";
    }
}

static inline const char *iotdata_node_tlv_status_image_state_str(const uint8_t state) {
    switch (state) {
    case IOTDATA_NODE_STATUS_IMAGE_STATE_VALID:
        return "valid";
    case IOTDATA_NODE_STATUS_IMAGE_STATE_PENDING:
        return "pending";
    case IOTDATA_NODE_STATUS_IMAGE_STATE_NEW:
        return "new";
    case IOTDATA_NODE_STATUS_IMAGE_STATE_INVALID:
        return "invalid";
    case IOTDATA_NODE_STATUS_IMAGE_STATE_ABORTED:
        return "aborted";
    default:
        return "unknown";
    }
}

static inline const char *iotdata_node_tlv_status_mesh_state_str(const uint8_t state) {
    switch (state) {
    case IOTDATA_NODE_STATUS_MESH_STATE_DETACHED:
        return "detached";
    case IOTDATA_NODE_STATUS_MESH_STATE_SEARCHING:
        return "searching";
    case IOTDATA_NODE_STATUS_MESH_STATE_JOINED:
        return "joined";
    case IOTDATA_NODE_STATUS_MESH_STATE_ORPHANED:
        return "orphaned";
    case IOTDATA_NODE_STATUS_MESH_STATE_GATEWAY:
        return "gateway";
    default:
        return "unknown";
    }
}

/* -------------------------------------------------------------------------
 * RECEIVE
 *
 * Reading the advertisement a node puts in its own outbound frame. Every key is optional, so an
 * empty payload is the complete message "listening, for anything, for a period I am not stating" --
 * which is why absence of a key means "no restriction" rather than "restricted to nothing".
 * ----------------------------------------------------------------------- */

typedef struct {
    uint16_t duration_s; /* 0 when unstated: assume IOTDATA_NODE_RECEIVE_WINDOW_S_DEFAULT */
    uint32_t types;      /* bitmask, bit N = TLV type N; meaningless unless has_types */
    uint32_t delay_s;    /* until the window OPENS; 0, stated or not, means it is open now */
    bool has_duration, has_types, has_delay;
} iotdata_node_receive_t;

static inline void iotdata_node_receive_parse(const uint8_t *const kv, const size_t kvlen, iotdata_node_receive_t *const out) {
    *out = (iotdata_node_receive_t){ 0 };
    size_t cur = 0;
    uint8_t key, vlen;
    const uint8_t *val;
    while (iotdata_kvr_next(kv, kvlen, &cur, &key, &val, &vlen)) {
        if (key == IOTDATA_NODE_RECEIVE_DURATION_S) {
            out->duration_s = iotdata_kvr_u16(val, vlen, 0);
            out->has_duration = true;
        } else if (key == IOTDATA_NODE_RECEIVE_TYPES) {
            out->types = iotdata_kvr_u32(val, vlen, 0);
            out->has_types = true;
        } else if (key == IOTDATA_NODE_RECEIVE_DELAY_S) {
            const uint32_t delay_s = iotdata_kvr_u32(val, vlen, 0);
            out->delay_s = (delay_s > IOTDATA_NODE_RECEIVE_DELAY_S_MAX) ? (uint32_t)IOTDATA_NODE_RECEIVE_DELAY_S_MAX : delay_s;
            out->has_delay = true;
        }
    }
}

/* Build a RECEIVE payload. duration_s 0, types 0 and delay_s 0 are each "unstated", and all three
   unstated leaves the payload empty -- which is the complete message "listening, for anything".
   A zero delay is the ordinary case and says nothing BECAUSE it has nothing to say: the window is
   open now, which is what a reader of an absent key already concludes. */
static inline size_t iotdata_node_receive_build(uint8_t *const buf, const size_t size, const uint16_t duration_s, const uint32_t types, const uint32_t delay_s) {
    iotdata_kvr_t kv;
    iotdata_kvr_init(&kv, buf, size);
    if (duration_s != 0)
        iotdata_kvr_add_u16(&kv, IOTDATA_NODE_RECEIVE_DURATION_S, duration_s);
    if (types != 0)
        iotdata_kvr_add_u32(&kv, IOTDATA_NODE_RECEIVE_TYPES, types);
    if (delay_s != 0)
        iotdata_kvr_add_u32(&kv, IOTDATA_NODE_RECEIVE_DELAY_S, (delay_s > IOTDATA_NODE_RECEIVE_DELAY_S_MAX) ? (uint32_t)IOTDATA_NODE_RECEIVE_DELAY_S_MAX : delay_s);
    return kv.overflow ? 0 : kv.len;
}

/* The two header predicates every node applies to an arriving frame. Kept here rather than in each
   app so "what counts as addressed to me" has one definition. */
static inline bool iotdata_node_is_down(const uint16_t sequence) {
    return sequence == IOTDATA_SEQUENCE_DOWN;
}

static inline bool iotdata_node_addressed_to(const uint16_t header_station, const uint16_t my_station) {
    return header_station == my_station || header_station == IOTDATA_STATION_BROADCAST;
}

/* Find a RECEIVE advertisement in an already-decoded frame. Decoding is the expensive part, so a
   caller with a hold table should check that it holds something for this station FIRST. */
static inline bool iotdata_node_receive_find(const iotdata_decoder_t *const dec, iotdata_node_receive_t *const out) {
    for (uint8_t i = 0; i < dec->tlv_count; i++)
        if (dec->tlv[i].type == IOTDATA_NODE_TLV_RECEIVE && dec->tlv[i].format == IOTDATA_TLV_FMT_RAW) {
            iotdata_node_receive_parse(dec->tlv[i].raw, dec->tlv[i].length, out);
            return true;
        }
    return false;
}

/* Would this node accept a frame carrying `type`? An unstated TYPES means no restriction. */
static inline bool iotdata_node_receive_accepts(const iotdata_node_receive_t *const r, const uint8_t type) {
    if (!r->has_types)
        return true;
    return type <= IOTDATA_TLV_TYPE_SYSTEM_MAX && ((r->types >> type) & 1u) != 0u;
}

/* A station that sleeps STATES its window; absence means "assume the default" rather than "I am
   taking responsibility", because a holder has to decide whether a frame fits before sending it and
   cannot do that against an unknown. There is no "always on" station in this model: a permanently
   listening node advertises a very large window and is handled by exactly the same rules. */
#ifndef IOTDATA_NODE_RECEIVE_WINDOW_S_DEFAULT
#define IOTDATA_NODE_RECEIVE_WINDOW_S_DEFAULT 5u
#endif

/* Safety room inside a window, beyond the frame's own airtime. FIXED rather than proportional: the
   uncertainty being covered is the delay between deciding to send and the frame leaving -- queue
   depth and transmit jitter -- and that does not scale with the frame.
 *
 * MILLISECONDS, though the window itself is stated in SECONDS. The unit on the wire is the
   operator's, because nobody states a receive window to the millisecond; the arithmetic below is a
   holder's, and a holder's clock is in ticks. Rounded up to a whole second this margin would be
   four times the jitter it covers, and would put a 1s window out of reach of every frame. */
#ifndef IOTDATA_NODE_RECEIVE_MARGIN_MS
#define IOTDATA_NODE_RECEIVE_MARGIN_MS 250u
#endif

static inline uint32_t iotdata_node_receive_window_s(const iotdata_node_receive_t *const r) {
    return (r->has_duration && r->duration_s > 0) ? (uint32_t)r->duration_s : (uint32_t)IOTDATA_NODE_RECEIVE_WINDOW_S_DEFAULT;
}

/* Seconds until that window OPENS, where 0 means it is open now -- which is also what an
   advertisement carrying no DELAY_S says, so a holder needs no has_delay test of its own. */
static inline uint32_t iotdata_node_receive_delay_s(const iotdata_node_receive_t *const r) {
    return r->has_delay ? r->delay_s : 0u;
}

/* Does `bytes` fit in `window_ms` at `bps`, with the margin? MILLISECONDS, and this is the form a
   holder wants: what it has is the window REMAINING on its own clock, which seconds cannot state.
 *
 * Nor can whole seconds state the AIRTIME. At 2400bps a maximum-size frame is 0.853s, so an
   integer-second airtime is ZERO for every frame this protocol can produce -- the term only
   survives below 2048bps -- and the test silently collapses into "is there a second left". */
static inline bool iotdata_node_receive_fits_ms(const size_t bytes, const uint32_t bps, const uint32_t window_ms) {
    return bps == 0 || (((uint32_t)((bytes * 8u * 1000u) / bps) + (uint32_t)IOTDATA_NODE_RECEIVE_MARGIN_MS) <= window_ms);
}

/* The same question against an ADVERTISED window, which is the unit a RECEIVE carries. */
static inline bool iotdata_node_receive_fits_s(const size_t bytes, const uint32_t bps, const uint32_t window_s) {
    return iotdata_node_receive_fits_ms(bytes, bps, window_s * 1000u);
}

/* Is the window this station advertised long enough to be worth transmitting `bytes` into? */
static inline bool iotdata_node_receive_fits(const iotdata_node_receive_t *const r, const size_t bytes, const uint32_t bps) {
    return iotdata_node_receive_fits_s(bytes, bps, iotdata_node_receive_window_s(r));
}

/* -------------------------------------------------------------------------
 * CONTENT codec  (NOTES_CONTENT.md §3, §5)
 *
 * CONTENT is the one system TLV that is NOT a kvr. All three sub-kinds share one 32-bit header --
 * sub-kind:4 | tag:4 | id:24 -- so a decoder reads four bytes and switches on a nibble, and what
 * follows is packed positional:
 *
 *   MANIFEST : header | size:u24 | hash:u64 | sig-id:u24 | expiry:u16 | encoding:u8 | name:NUL
 *   RANGES   : header | maxframes:4 | reserved:4 | [ start:u16, count:u8 ] * N
 *   CHUNKS   : header |                            [ start:u16, count:u8, data ] * M
 *
 * ONLY MANIFEST IS HERE. The other two arrive with the requester and the responder, where their
 * tests can be about behaviour rather than round-trips; the header they share is already below.
 *
 * THE ID IS ALWAYS THE CONTENT-ID, AND THE TAG MEANS SOMETHING DIFFERENT IN EACH, which is what
 * lets one header serve all three: the generation in MANIFEST, the requester's attempt in RANGES,
 * and that attempt echoed back in CHUNKS.
 *
 * ONE MANIFEST PER TLV. A frame offering several flavours carries several MANIFEST TLVs, which the
 * framing already allows -- so there is no repeating group to delimit here, no entry key, no
 * nesting, and no length field that can disagree with the TLV's own.
 *
 * `iotdata_content_*` IS THE WIRE; `iotdata_node_content_*` IS A NODE'S STORE, in
 * iotdata-platform. Two namespaces on purpose: the store is written against a backend and nothing
 * else, and is tested on a host without this library, so it cannot be where the codec lives. The
 * spelling follows NOTES_CONTENT §13, which fixed these three names before either existed.
 *
 * WHAT THIS VALIDATES, AND WHAT IT DOES NOT. Structure only: the length, the sub-kind, and that
 * the name's terminator falls inside the value. Whether the id is ASSIGNABLE (§4 makes the top
 * twelve bits 0x000 and 0xFFF malformed by construction) and whether an expiry has run out are
 * questions about MEANING, and they belong to whoever keeps the table -- which is the store, for
 * the reason above.
 * ----------------------------------------------------------------------- */

#define IOTDATA_CONTENT_MANIFEST                    0x0 /* one manifest, one content-id */
#define IOTDATA_CONTENT_RANGES                      0x1 /* which chunks are wanted      */
#define IOTDATA_CONTENT_CHUNKS                      0x2 /* the chunks themselves        */

#define IOTDATA_CONTENT_HEADER_SIZE                 4u
#define IOTDATA_CONTENT_MANIFEST_SIZE               22u /* the header, the six fixed fields, and a lone NUL */
#define IOTDATA_CONTENT_TAG_MAX                     0x0Fu
#define IOTDATA_CONTENT_ID_MAX                      0xFFFFFFu
#define IOTDATA_CONTENT_SIZE_MAX                    0xFFFFFFu

/* §4: chunks are 32 bytes system-wide and the index is u16, so 2 MiB is the ceiling an object
   actually has -- `size` is u24 and carries headroom it will never use. The wider field is kept
   because the only route to two bytes is counting chunks and carrying the final short chunk's
   length separately, which is the same three bytes with an extra field and a padding question.
 *
 * d_module_filestore.h states this number too, as D_FILESTORE_CHUNK_BYTES, because a d_ module
 * must be includable without this library. Neither can include the other, so the duplicate is
 * unavoidable -- iotdata_node_content_control.h sees both and asserts they agree. */
#define IOTDATA_CONTENT_CHUNK_BYTES                 32u
#define IOTDATA_CONTENT_CHUNKS_MAX                  65536u
#define IOTDATA_CONTENT_OBJECT_MAX                  (IOTDATA_CONTENT_CHUNKS_MAX * IOTDATA_CONTENT_CHUNK_BYTES)

/* §3: minutes from receipt, never an absolute time -- every node has a monotonic clock and none of
   them need a shared one. Minutes because u16 seconds caps at 18 hours and a 512 KiB transfer at a
   1% duty cycle takes two days: the offer would expire mid-transfer. */
#define IOTDATA_CONTENT_EXPIRY_REVOKED              0x0000u /* re-advertise with this and every holder drops it */
#define IOTDATA_CONTENT_EXPIRY_INDEFINITE           0xFFFFu /* the COMMON case: an offer stands until replaced  */

/* §3: a sig-id of 0 says THIS IS a signature stream, which is the base case rather than an
   exception -- naming a stream for a stream would recurse without end. It needs no flag because
   §4 already makes 0x000xxx unassignable, so the value was never available to mean anything else.
 *
 * SO THE FIELD IS MANDATORY WHERE A PERSON STATES IT AND FORGIVING EVERYWHERE ELSE, which is how
 * §3's "always provided, optional to use" lands in code. The split, decided rather than drifted
 * into:
 *
 *   this codec, and the offers table above it, take ANY value including 0. A manifest arriving off
 *   the air may legitimately be a signature stream's own, and refusing one would make this
 *   implementation the arbiter of somebody else's.
 *
 *   the two places a PERSON describes an offer -- the control vocabulary's argv parser and the
 *   control tool -- have NO DEFAULT for it and will not build the command without one. Forgetting
 *   the stream is therefore impossible, while saying `self` (the deliberate zero, for a stream's
 *   own manifest) stays available.
 *
 * In practice that makes it mandatory by design and survivable by implementation, and it needs no
 * second sentinel: 0 keeps the one meaning §3 gave it, because the only way to send it is to say
 * so on purpose. */
#define IOTDATA_CONTENT_SIG_NONE                    0x000000u

/* §3's encoding byte: what it IS, and how it was wrapped, as two nibbles. The nibbles answer "can
   I decode this at all", which every node including an 8-bit one must decide without parsing a
   string; the name is for the human and for OTA platform/semver matching.
 *
 * THE HIGH BIT OF EACH NIBBLE MEANS PROPRIETARY, and it earns its place: an unknown STANDARD value
 * means "my firmware is older than this manifest" and a newer build might cope, where an unknown
 * PROPRIETARY one means "this was never meant for me". One bit tells a version problem from a
 * scope problem. */
#define IOTDATA_CONTENT_TYPE_BINARY                 0x0
#define IOTDATA_CONTENT_TYPE_BSDIFF                 0x1
#define IOTDATA_CONTENT_TYPE_TARBALL                0x2
#define IOTDATA_CONTENT_TYPE_ZIPFILE                0x3
#define IOTDATA_CONTENT_COMPRESS_NONE               0x0
#define IOTDATA_CONTENT_COMPRESS_HEATSHRINK         0x1
#define IOTDATA_CONTENT_COMPRESS_XZ                 0x2
#define IOTDATA_CONTENT_COMPRESS_GZIP               0x3
#define IOTDATA_CONTENT_NIBBLE_PROPRIETARY          0x8 /* set in either nibble */

#define IOTDATA_CONTENT_ENCODING(type, compression) ((uint8_t)((((uint8_t)(type) & 0x0Fu) << 4) | ((uint8_t)(compression) & 0x0Fu)))

static inline uint8_t iotdata_content_encoding_type(const uint8_t encoding) {
    return (uint8_t)(encoding >> 4);
}
static inline uint8_t iotdata_content_encoding_compression(const uint8_t encoding) {
    return (uint8_t)(encoding & 0x0Fu);
}
static inline bool iotdata_content_nibble_is_proprietary(const uint8_t nibble) {
    return (nibble & (uint8_t)IOTDATA_CONTENT_NIBBLE_PROPRIETARY) != 0u;
}

/* 32 bytes is a RECOMMENDATION and not a limit (§3): nothing breaks at 200, you simply fit fewer
   manifests per frame -- an entry is 22 bytes without a name, so 32 keeps four to a frame and 64
   drops it to three. It is here for whoever needs a number to size a buffer by, and the codec does
   not enforce it. */
#define IOTDATA_CONTENT_NAME_RECOMMENDED 32u

/* §3's manifest. `name` POINTS INTO THE VALUE after a parse, with no copy and no terminator to
   append, which is the reason it is NUL-terminated on the wire rather than length-prefixed -- so
   it is valid only as long as the frame buffer is, and anything keeping a manifest copies it. It
   is never NULL after a successful parse: a lone NUL is no name and reads as "". */
typedef struct {
    uint32_t id;        /* the header's, u24 */
    uint8_t generation; /* the header's tag: bumped by the advertiser on every re-origination */
    uint32_t size;      /* u24, of the ON-AIR object, before any decoding */
    uint64_t hash;      /* CRC-64/XZ of that whole on-air object */
    uint32_t sig_id;    /* u24, the block-hash stream; IOTDATA_CONTENT_SIG_NONE = this IS one */
    uint16_t expiry_m;  /* minutes from receipt */
    uint8_t encoding;   /* content-type:4 | compression:4 */
    const char *name;   /* free text, and what it MEANS is the application's (§3) */
} iotdata_content_manifest_t;

/* The header every sub-kind starts with. Returns the length written, or 0. */
static inline size_t iotdata_content_header_pack(uint8_t *const buf, const size_t size, const uint8_t kind, const uint8_t tag, const uint32_t id) {
    if (buf == NULL || size < (size_t)IOTDATA_CONTENT_HEADER_SIZE || kind > 0x0Fu || tag > (uint8_t)IOTDATA_CONTENT_TAG_MAX || id > (uint32_t)IOTDATA_CONTENT_ID_MAX)
        return 0;
    buf[0] = (uint8_t)((uint8_t)(kind << 4) | tag);
    iotdata_node_entry_put_u24(buf, 1, id);
    return (size_t)IOTDATA_CONTENT_HEADER_SIZE;
}

/* Read it back. Any out pointer may be NULL -- a reader switching on the sub-kind wants only that
   one, and asking for the id before it knows what it is looking at would be premature. */
static inline bool iotdata_content_header_parse(const uint8_t *const val, const size_t vlen, uint8_t *const kind, uint8_t *const tag, uint32_t *const id) {
    if (val == NULL || vlen < (size_t)IOTDATA_CONTENT_HEADER_SIZE)
        return false;
    if (kind != NULL)
        *kind = (uint8_t)(val[0] >> 4);
    if (tag != NULL)
        *tag = (uint8_t)(val[0] & 0x0Fu);
    if (id != NULL)
        *id = iotdata_node_entry_get_u24(val, 1);
    return true;
}

/* One MANIFEST TLV's value. Returns the length written, or 0 if it does not fit -- a manifest is
   never truncated to fit, because a half-stated offer is not a smaller offer. */
static inline size_t iotdata_content_manifest_pack(uint8_t *const buf, const size_t size, const iotdata_content_manifest_t *const m) {
    if (buf == NULL || m == NULL)
        return 0;
    const char *const name = (m->name != NULL) ? m->name : "";
    const size_t nlen = strlen(name), need = (size_t)IOTDATA_CONTENT_MANIFEST_SIZE + nlen;
    if (need > size || m->size > (uint32_t)IOTDATA_CONTENT_SIZE_MAX || m->sig_id > (uint32_t)IOTDATA_CONTENT_ID_MAX)
        return 0;
    if (iotdata_content_header_pack(buf, size, (uint8_t)IOTDATA_CONTENT_MANIFEST, m->generation, m->id) == 0)
        return 0;
    iotdata_node_entry_put_u24(buf, 4, m->size);
    iotdata_node_entry_put_u64(buf, 7, m->hash);
    iotdata_node_entry_put_u24(buf, 15, m->sig_id);
    iotdata_node_entry_put_u16(buf, 18, m->expiry_m);
    iotdata_node_entry_put_u8(buf, 20, m->encoding);
    memcpy(&buf[21], name, nlen);
    buf[21 + nlen] = '\0';
    return need;
}

/* Read one back. A value LONGER than the manifest it states is accepted and its tail ignored:
   positional packing keeps a weak form of kvr's extensibility for nothing, because a field
   APPENDED after the name is simply never read by a decoder that stops when it has consumed what
   it knows. That is why new fields go at the end and never among these. */
static inline bool iotdata_content_manifest_parse(const uint8_t *const val, const size_t vlen, iotdata_content_manifest_t *const out) {
    uint8_t kind = 0, tag = 0;
    uint32_t id = 0;
    if (out == NULL || !iotdata_content_header_parse(val, vlen, &kind, &tag, &id))
        return false;
    if (kind != (uint8_t)IOTDATA_CONTENT_MANIFEST || vlen < (size_t)IOTDATA_CONTENT_MANIFEST_SIZE)
        return false;
    /* THE TERMINATOR MUST FALL INSIDE THE VALUE, and finding it is the only scan here. A value
       with no NUL from offset 21 on is not a manifest: there is no length field to consult for a
       second opinion, which is precisely the property that choice was made for. */
    size_t n = 21u;
    while (n < vlen && val[n] != '\0')
        n++;
    if (n >= vlen)
        return false;
    out->id = id;
    out->generation = tag;
    out->size = iotdata_node_entry_get_u24(val, 4);
    out->hash = iotdata_node_entry_get_u64(val, 7);
    out->sig_id = iotdata_node_entry_get_u24(val, 15);
    out->expiry_m = iotdata_node_entry_get_u16(val, 18);
    out->encoding = val[20];
    out->name = (const char *)&val[21];
    return true;
}

/* How many 32-byte chunks an object of this many bytes occupies -- the final one is short whenever
   the size is not a multiple of 32, and the wire has no special case for it (§4). 0 bytes is 0
   chunks, which is not a legal object but is the honest answer. */
static inline uint32_t iotdata_content_chunks_for(const uint32_t size) {
    return (size + (uint32_t)IOTDATA_CONTENT_CHUNK_BYTES - 1u) / (uint32_t)IOTDATA_CONTENT_CHUNK_BYTES;
}

/* -------------------------------------------------------------------------
 * VARIANT codec
 *
 * Packs one variant into the value of an ENTRY or a NAMES pair, and reads either back. ENTRY is a
 * variant number then a big-endian u16 per presence slot, so there is no bit cursor and nothing
 * straddles a byte: it used to pack 12-bit ids across byte boundaries in a two-phase pattern,
 * which the move to a 16-bit global id space made unnecessary.
 * ----------------------------------------------------------------------- */

/* Presence slots addressed by a definition with this many presence bytes: the first byte spends
   two bits on the extension and TLV flags, every later byte only one. */
static inline size_t iotdata_node_variant_slots(const uint8_t num_pres_bytes) {
    return (num_pres_bytes == 0) ? 0u : (size_t)IOTDATA_PRES0_DATA_FIELDS + (size_t)IOTDATA_PRESN_DATA_FIELDS * (size_t)(num_pres_bytes - 1u);
}

/* A build-local field type to the identifier that means the same thing everywhere. This is the
   whole reason the identifiers exist: what a decoder is told must not depend on how the node that
   told it was compiled, and iotdata_field_type_t does depend on exactly that.

   Generated from IOTDATA_FIELDS_SELECTED, so a field that this build enabled has an answer here
   by construction and one it did not cannot be asked about. Everything else -- NONE, a reserved
   type, a value from nowhere -- falls to the default and reads as NONE, which is the same answer
   the old guards gave and needs no separate check. */
static inline uint16_t iotdata_node_variant_field_id(const iotdata_field_type_t type) {
    switch ((int)type) {
#define IOTDATA_NODE_VARIANT_FIELD_ID_VISITOR_(name) \
    case IOTDATA_FIELD_##name: \
        return IOTDATA_FIELD_ID_##name;
        IOTDATA_FIELDS_SELECTED(IOTDATA_NODE_VARIANT_FIELD_ID_VISITOR_)
#undef IOTDATA_NODE_VARIANT_FIELD_ID_VISITOR_
    default:
        return IOTDATA_NODE_VARIANT_FIELD_NONE;
    }
}

/* NOTE, while the identifiers are still assigned by hand: nothing above catches two fields given
   the SAME identifier. The case labels here are the enum's ordinals, which are distinct whatever
   the identifiers say, so a clash shows up only as two slots on the wire claiming to be the same
   field. Checking that belongs to the generator, which sees the whole set at once rather than
   just what one build enabled. */

/* How many slots a definition actually states, with trailing empties trimmed: a definition with
   two fields in a three-byte presence map would otherwise spend 50 bytes saying "nothing" 25
   times. A slot past the end reads as NONE, so the trimmed and untrimmed forms decode the same. */
static inline size_t iotdata_node_variant_stated_slots(const iotdata_variant_def_t *const def) {
    if (def == NULL)
        return 0;
    size_t slots = iotdata_node_variant_slots(def->num_pres_bytes);
    if (slots > IOTDATA_MAX_DATA_FIELDS)
        slots = IOTDATA_MAX_DATA_FIELDS;
    while (slots > 0 && iotdata_node_variant_field_id(def->fields[slots - 1u].type) == IOTDATA_NODE_VARIANT_FIELD_NONE)
        slots--;
    return slots;
}

/* Encode one ENTRY value. Returns the length, or 0 if it does not fit. */
static inline size_t iotdata_node_variant_encode(const iotdata_variant_def_t *const def, const uint8_t variant, uint8_t *const buf, const size_t size) {
    if (def == NULL || buf == NULL || size < 1u)
        return 0;
    const size_t slots = iotdata_node_variant_stated_slots(def), need = 1u + slots * 2u;
    if (need > size || need > 0xFFu)
        return 0;
    buf[0] = variant;
    for (size_t i = 0; i < slots; i++) {
        const uint16_t id = iotdata_node_variant_field_id(def->fields[i].type);
        buf[1u + i * 2u] = (uint8_t)(id >> 8);
        buf[2u + i * 2u] = (uint8_t)id;
    }
    return need;
}

/* Encode one NAMES value: the variant's name, then one per slot in slot order, each NUL-terminated.
   Names that do not fit are dropped from the TAIL rather than failing the value -- they are
   descriptive, and a reader takes an absent one as "not stated". Returns the length, or 0 if not
   even the variant's own name fits. */
static inline size_t iotdata_node_variant_encode_names(const iotdata_variant_def_t *const def, const uint8_t variant, uint8_t *const buf, const size_t size) {
    if (def == NULL || buf == NULL || size < 2u)
        return 0;
    const size_t cap = (size < 0xFFu) ? size : 0xFFu;
    const char *const vname = (def->name != NULL) ? def->name : "";
    size_t n = 1u, l = strlen(vname);
    if (1u + l + 1u > cap)
        return 0;
    buf[0] = variant;
    memcpy(&buf[n], vname, l);
    n += l;
    buf[n++] = '\0';
    const size_t slots = iotdata_node_variant_stated_slots(def);
    for (size_t i = 0; i < slots; i++) {
        const char *const f = (def->fields[i].label != NULL) ? def->fields[i].label : "";
        l = strlen(f);
        if (n + l + 1u > cap)
            break; /* the tail is dropped, not the value */
        memcpy(&buf[n], f, l);
        n += l;
        buf[n++] = '\0';
    }
    return n;
}

/* The variant a value describes, for either key. NONE if the value is malformed. */
static inline uint8_t iotdata_node_variant_of(const uint8_t *const v, const size_t vlen) {
    if (v == NULL || vlen < 1u || v[0] > IOTDATA_VARIANT_MAX)
        return IOTDATA_NODE_VARIANT_NONE;
    return v[0];
}

/* How many slots an ENTRY value states. An odd remainder cannot be an array of u16 and reads as 0. */
static inline size_t iotdata_node_variant_decode(const uint8_t *const v, const size_t vlen) {
    if (iotdata_node_variant_of(v, vlen) == IOTDATA_NODE_VARIANT_NONE || ((vlen - 1u) % 2u) != 0u)
        return 0;
    return (vlen - 1u) / 2u;
}

/* The field in one slot of an ENTRY value. Past the end is NONE, which is what makes trimming safe. */
static inline uint16_t iotdata_node_variant_field_at(const uint8_t *const v, const size_t vlen, const size_t slot) {
    if (slot >= iotdata_node_variant_decode(v, vlen))
        return IOTDATA_NODE_VARIANT_FIELD_NONE;
    return (uint16_t)(((uint16_t)v[1u + slot * 2u] << 8) | v[2u + slot * 2u]);
}

/* A name from a NAMES value: index 0 is the variant's own, 1..N the field in slot 0..N-1. Returns
   NULL when that name was not stated, which includes every index past a dropped tail. The result
   points into the value and is NUL-terminated there. */
static inline const char *iotdata_node_variant_name_at(const uint8_t *const v, const size_t vlen, const size_t index) {
    if (iotdata_node_variant_of(v, vlen) == IOTDATA_NODE_VARIANT_NONE)
        return NULL;
    size_t at = 1u;
    for (size_t i = 0;; i++) {
        if (at >= vlen)
            return NULL;
        const size_t start = at;
        while (at < vlen && v[at] != 0u)
            at++;
        if (at >= vlen)
            return NULL; /* unterminated: malformed rather than read past */
        at++;
        if (i == index)
            return (const char *)&v[start];
    }
}

#endif /* IOTDATA_NODE_H */
