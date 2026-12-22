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
 * WHAT encode, decode AND parse MEAN, across every node header
 *
 * One axis, and every name on it is relative to the same end:
 *
 *     wire bytes   <--  encode --   a struct   --  decode -->   JSON, or a string a human reads
 *
 * encode always moves TOWARD the compact form a frame carries; decode always moves AWAY from it,
 * toward whoever has to read the thing. So iotdata_node_status_encode() fills a kvr,
 * iotdata_node_receive_decode() takes one apart, and iotdata_node_status_decode_json() renders
 * one for a subscriber. Where a function crosses the whole line it still reads correctly:
 * iotdata_node_control_encode_json() consumes an operator's JSON and yields a command bound for
 * the air, which is the encode direction however it is spelled.
 *
 * THE TRAP is the rule "encode means serialise, so struct -> JSON must be encode". It does not
 * here: JSON is the READER's end of the axis, not a second wire. Flipping the _json names to match
 * that guess would put `encode` on both ends of one line and leave no word for the direction a
 * frame actually travels.
 *
 * parse IS A THIRD WORD, AND IT IS NOT ON THE AXIS. It means the input is TEXT a person wrote --
 * a console line, a .cfg row -- rather than bytes off the air:
 *
 *     iotdata_node_settings_rules_parse()   "status:3600 version:0" -> rules
 *     _iotdata_node_config_parse()          one .cfg value           -> a typed config value
 *
 * Those two are deliberately NOT *_encode, though by the axis that is the direction they move.
 * `settings_rules_encode(text, ...)` would read as "produce text", which is the opposite of what
 * it does. Keeping `parse` for text makes the input type visible in the name: a function with
 * `parse` in it takes a string, and one with `encode` or `decode` takes a struct or a frame.
 *
 * TWO LEVELS, AND THE PLAIN NAME IS THE TLV'S. Most subjects have one encoder, so `<subject>_encode`
 * is unambiguous. CONFIG and VARIANT have two -- one for a single row or entry, one for the whole
 * TLV -- and there the plain name belongs to the TLV, because that is the one a build table calls
 * and the one every other subject's plain name means. The item level says what one item is:
 *
 *     iotdata_node_config_encode()          the whole CONFIG value, paged
 *     iotdata_node_config_encode_row()      one [id|type][value] record
 *     iotdata_node_config_decode_row()      one record back into the table
 *     iotdata_node_variant_encode()         the whole VARIANT value, paged
 *     iotdata_node_variant_encode_ids()     one variant's field ids    } one per FLAVOUR,
 *     iotdata_node_variant_encode_labels()  one variant's slot labels  } which is what a
 *     iotdata_node_variant_encode_name()    one variant's own name     } VARIANT key selects
 *     iotdata_node_variant_ids_count()      how many slots one states
 *
 * VARIANT is the one that shows why the suffix is not pedantry: its plain `_encode` is the TLV and
 * its plain `_decode` WAS the single entry, so one subject had the two levels on the same unmarked
 * name pointing opposite ways. Nothing caught it, because the two were never called together.
 *
 * WORTH KNOWING WHY THIS NEEDED SAYING: before the rename these two levels used different words
 * -- `encode`/`decode` at the item level and `pack` at the TLV level -- so the collision was
 * invisible until both levels wanted the same word. Unifying on one axis is what exposed it, and
 * a suffix is the honest fix: the level is a real distinction and the old names hid it behind a
 * synonym rather than stating it.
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
 *
 * TWO PAIRS, AND THE PAIRS ARE WHAT THE SPLIT IS FOR (2026-11-27). Driving a node used to be one
 * type, CONTROL, carrying two keys: REQUEST (what you may ASK) and CONTROL (what you may TELL).
 * Those are not two halves of one thing, they are one half each of two:
 *
 *   REQUEST + SETTINGS   the NODE PLATFORM's pair. Fixed. An application can neither alter nor
 *                        extend either -- asking is asking, whatever the device is, and SETTINGS
 *                        is the protocol's own state. Both still take a PROPRIETARY subject, so a
 *                        vendor's own type is askable without the vocabulary moving.
 *   CONTROL + CONFIG     the APPLICATION's pair, and exactly parallel to each other. CONFIG's
 *                        system key half has always been reserved and empty because the rows are
 *                        the device's; CONTROL's verbs are the device's for the same reason.
 *
 * So "what the protocol does" and "what this device does" are now two axes instead of one type
 * carrying both. The line was already drawn -- it was CONTROL's two keys, and it was separately
 * selectable as `ctrl request` / `ctrl control` -- and this is that line promoted from a key to a
 * type. Promoting it left the old key as a constant, which is why the keys are gone and the SUBJECT
 * is the key: see REQUEST (0x0A) AND CONTROL (0x03): THE SUBJECT IS THE KEY below.
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_TLV_RECEIVE                       0x00 /* when this node can be reached (see RECEIVE above)  */
#define IOTDATA_NODE_TLV_VERSION                       0x01 /* what this node IS: firmware, hardware, platform    */
#define IOTDATA_NODE_TLV_VARIANT                       0x02 /* which telemetry variant it is producing            */
#define IOTDATA_NODE_TLV_STATUS                        0x04 /* how it is DOING: uptime, restarts, supply, heap    */
#define IOTDATA_NODE_TLV_CONFIG                        0x05 /* settable operating parameters                      */
#define IOTDATA_NODE_TLV_CONTROL                       0x03 /* commands TO a node, and its command inventory      */
#define IOTDATA_NODE_TLV_DIAGNOSTICS                   0x06 /* recorded diagnostic data (blackbox)                */
#define IOTDATA_NODE_TLV_CONTENT                       0x07 /* bulk payload: firmware image, user data            */
#define IOTDATA_NODE_TLV_DISCRIMINATOR                 0x08 /* opaque bytes; a hash-changer                       */
#define IOTDATA_NODE_TLV_SETTINGS                      0x09 /* the PROTOCOL's own settings: read and write        */
#define IOTDATA_NODE_TLV_REQUEST                       0x0A /* questions TO a node, and what it may be ASKED      */
#define IOTDATA_NODE_TLV_SYSTEM_LAST                   IOTDATA_NODE_TLV_REQUEST
#define IOTDATA_NODE_TLV_SYSTEM_COUNT                  (IOTDATA_NODE_TLV_SYSTEM_LAST + 1)
#define IOTDATA_NODE_TLV_NONE                          0xFF /* sentinal, not encodeable */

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

#define IOTDATA_NODE_RECEIVE_DURATION_S                0x00 /* u16 seconds the receiver stays on                 */
/* u16 bitmask, bit N = "I accept SYSTEM TLV type N". It was a u32 documented over the whole TLV
   space, which ends at IOTDATA_TLV_TYPE_MAX = 63 -- so types 32..63 had no bit and the field's width
   disagreed with the space it addressed. Narrowed rather than widened, because the set worth
   narrowing a window to is the system set: 16 bits cover 0x00..0x0F against a system space that ends
   at 0x0A, and a proprietary type is not something a holder can reason about anyway. Nothing ever
   set it, so no frame on the air carried it and the width cost nothing to change. */
#define IOTDATA_NODE_RECEIVE_TYPES                     0x01 /* u16 bitmask, bit N = "I accept system TLV type N" */
/* FUTURE IMPLEMENTATION, and the state of it is written down rather than left to be rediscovered:
   the codec is complete at both ends, NO PRODUCER states a delay (iotdata_node_receive_append()
   passes 0), and a holder records the opening INSTANT but arms no timer for it -- so a delayed
   window is HELD rather than mis-delivered, and costs a delivery rather than earning one. The
   missing half is the trigger. Specified in NOTES_NODE §3.1, which also keeps the reason a delay is
   an ANNOUNCEMENT and not a setting. */
#define IOTDATA_NODE_RECEIVE_DELAY_S                   0x02 /* u32 seconds until it opens; absent = 0 = now      */
/* WHAT THE WINDOW IS FOR, at the granularity that matters: a u16 bitmask over CONTENT's KIND
 * vocabulary (IOTDATA_CONTENT_KIND_*), bit N = "I accept kind N". 0 narrows nothing.
 *
 * A SECOND MASK BESIDE TYPES, AND NOT A REPLACEMENT FOR IT, because the two are over different
 * vocabularies and only this one can express the thing a sleepy node actually wants. TYPES is over
 * TLV types, so the finest it can say about content is "CONTENT, or not" -- and a firmware image
 * and a thumbnail are both CONTENT. What a duty-cycled sensor wants to say is "firmware on the six
 * hourly window, thumbnails on every window", which is two RECEIVE rules with different periods
 * and different masks, and is not sayable at all without a kind.
 *
 * IT IS AN ADVISORY THAT SAVES AIRTIME, NOT A BARRIER. The receiving application decides what it
 * does with what arrives, exactly as it always did; what the mask buys is that a sender need not
 * spend a window -- and the node's wake, and its battery -- offering something that was going to be
 * refused. So a holder SHOULD honour it and a holder that ignores it is wasteful rather than wrong.
 *
 * SENT, RECEIVED AND STORED, AND NOTHING ACTS ON IT YET (U2, deliberately). The two acts it is for
 * belong with the content transfer: a relay or gateway withholding manifests and content outside
 * the mask, and a receiver screening what arrives anyway. Both want MANIFEST to state an object's
 * kind, which it does not yet -- noted in NOTES_CONTENT. */
#define IOTDATA_NODE_RECEIVE_KINDS                     0x03 /* u16 bitmask, bit N = "I accept content kind N"    */

/* WHAT AN OBJECT IS FOR, which is a different question from what it is WRAPPED IN: the type nibble
 * above says binary / bsdiff / tarball / zipfile, and a KIND says firmware / coredump / snapshot /
 * thumbnail. TABLE 2b has promised this vocabulary as CONTENT's `specific` since the settings
 * redesign and left it [NOT DEFINED YET]; RECEIVE's window mask is the first thing that needs it
 * (U2), so it is defined here -- with CONTENT, which owns objects -- rather than beside the mask
 * that happens to use it.
 *
 * FOUR BITS, so sixteen kinds, so a u16 mask covers the whole space exactly. That is what makes a
 * window's "what is it for" a single field in a reporting rule.
 *
 * NOT YET STATED BY A MANIFEST. An object's kind has nowhere on the wire to live until MANIFEST
 * carries one, so nothing can SCREEN by kind yet -- see the note by IOTDATA_NODE_RECEIVE_KINDS. The
 * vocabulary is defined first because the mask that selects over it is what a node advertises, and
 * a mask whose values mean nothing agreed is worse than no mask. */
#define IOTDATA_CONTENT_KIND_FIRMWARE                  0x0 /* an image to RUN: the OTA case, and the expensive one */
#define IOTDATA_CONTENT_KIND_COREDUMP                  0x1 /* what a node left behind when it crashed  */
#define IOTDATA_CONTENT_KIND_SNAPSHOT                  0x2 /* a reading set or a log extract: data     */
#define IOTDATA_CONTENT_KIND_THUMBNAIL                 0x3 /* something to LOOK at: the cheap, frequent case */
#define IOTDATA_CONTENT_KIND_MAX                       0x0F
#define IOTDATA_CONTENT_KIND_BIT(k)                    ((uint16_t)(1u << ((uint8_t)(k) & (uint8_t)IOTDATA_CONTENT_KIND_MAX)))
#define IOTDATA_CONTENT_KINDS_ANY                      0x0000u /* a mask that narrows nothing: the default everywhere */

#define IOTDATA_NODE_RECEIVE_DELAY_S_MAX               (2u * 24u * 60u * 60u) /* safety measure */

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
 * and 8..15 the implementer's, and in every mask the top bit (0x800) says that the other eleven are
 * the implementer's too. A category that outgrows its eleven bits repeats its key. The keys and bits
 * themselves live in iotdata_node_version.h; one is worth knowing about from here, because other
 * parts of the protocol turn on it:
 *
 *   FEATURES / MESH            this node runs a mesh, so its STATUS carries the 0x40..0x7F range
 *                              and its CONTROL accepts the MESH subject
 *
 * PERSISTENCE IS NOT DECLARED (Matt, 2026-12-20). SETTINGS must survive a power cycle on every node,
 * so there is nothing to say about it.
 *
 * Everything is built by iotdata_node_version.h, which owns the per-platform detection and the
 * encoding. An application should not assemble these itself.
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_VERSION_HARDWARE                  0x00 /* "board/arch"                                   */
#define IOTDATA_NODE_VERSION_FIRMWARE                  0x01 /* "stack[+low]": what runs beneath the app       */
#define IOTDATA_NODE_VERSION_SOFTWARE                  0x02 /* "app/semver/stamp"                             */
#define IOTDATA_NODE_VERSION_SERIAL                    0x03 /* stable per-device id, never a removable NIC    */
#define IOTDATA_NODE_VERSION_CAPABILITIES              0x04 /* 16-bit entries: [key:4][mask:12], big-endian   */
#define IOTDATA_NODE_VERSION_IMAGE                     0x05 /* 16 RAW BYTES: the running image's hash         */
#define IOTDATA_NODE_VERSION_IMAGE_BYTES               16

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
 * THE KEY IS [ FLAVOUR : 3 ][ VARIANT : 4 ], AND THE HIGH BIT IS THE IMPLEMENTER'S:
 *
 *   0x00 | v   IDS     [ field id:u16 ] *        what a DECODER needs
 *   0x10 | v   LABELS  [ field name NUL ] *      what a PERSON needs, per slot
 *   0x20 | v   NAME    [ variant name NUL ]      what a PERSON needs, for the variant itself
 *   0x30..0x70           five flavours free
 *   0x80 | ..            the same split again, the implementer's
 *
 * THIS IS THE THIRD SHAPE AND THE REASON IS WORTH KEEPING, because the second was chosen for a
 * good reason that turned out to be the wrong trade. The key USED to be the variant number, which
 * spent the whole key space on one thing and left nowhere to say anything else about a variant. So
 * the number moved into the VALUE and the key became ENTRY/NAMES -- two keys, each repeated once
 * per variant, which bought the second aspect at one byte per pair. What that cost was not
 * obvious until VARIANT came up for testing: WITH THE NUMBER IN THE VALUE, A REQUEST CANNOT NAME A
 * VARIANT. A selection is a list of KEYS (see A SELECTION IS A LIST OF KEYS below), so "just
 * variant 3" was unsayable, and so was "variant 3's labels" -- a node with nine variants had to
 * send all nine or none. Splitting the key into a flavour and an index says both, and the value
 * loses its prefix byte because THE KEY ALREADY SAYS WHICH VARIANT. That is the same correction
 * REQUEST and CONTROL made when they dropped their fixed keys: a byte that repeats the key is a
 * constant, not a discriminator.
 *
 * WHY THREE FLAVOURS AND NOT TWO. NAMES used to be the variant's own name followed by one per
 * slot, so the cheapest useful question -- "what do you call your variants?" -- could only be
 * asked by also fetching every field label, which is the bulk of the payload. They are now
 * separate keys, and NAME is a few bytes.
 *
 * VARIANT 15 IS THE WILDCARD, and it is free because the protocol already excludes it:
 * IOTDATA_VARIANT_MAX is 14 and 15 is the mesh variant, which carries no telemetry and never
 * appears. So 0x0F is "IDS for every variant I produce", 0x1F every LABELS, 0x2F every NAME. This
 * is not a convenience: A RULE'S SCOPE IS A KEY WINDOW, [base:u8][mask:u8], which spans eight keys
 * -- so without a wildcard no rule could say "ids for every variant" at all, and the at-startup
 * rule every node ships with would have had no way to mean what it means. The wildcard is asked
 * FOR, never answered WITH: a reply always names a concrete variant, so a receiver never has to
 * resolve it.
 *
 *   request(VARIANT)                   -> EVERYTHING: every flavour of every variant
 *   request(VARIANT, 0x0F)             -> every variant's ids, and nothing else
 *   request(VARIANT, 0x03)             -> variant 3's ids, and nothing else
 *   request(VARIANT, 0x03, 0x13, 0x23) -> everything about variant 3
 *   request(VARIANT, 0x1F)             -> every variant's labels
 *   rule scope base 0x0F mask 0x01     -> ids for every variant
 *   rule scope mask 0                  -> the whole suite, labels and names included
 *
 * AN EMPTY SELECTION IS EVERYTHING, which is the general principle for every subject in this
 * header and which VARIANT alone used to break -- see iotdata_node_variant_selected() below for
 * why it broke it, why that defence is no longer needed, and what the change costs a startup
 * burst. A caller that wants only the machine-readable half asks for 0x0F.
 *
 * Ids are POSITIONAL: index N is the field carried by presence slot N, and an unused slot in the
 * MIDDLE is IOTDATA_NODE_VARIANT_FIELD_NONE rather than skipped, because dropping it would shift
 * every slot after it. TRAILING empty slots ARE dropped -- nothing follows them to shift -- so a
 * slot beyond the value's length reads as NONE. LABELS are one per stated slot in the same order,
 * and a slot without one is the empty string. They are DESCRIPTIVE and advisory: a decoder works
 * from the ids alone, and nothing may depend on a label being present, spelled a particular way,
 * or unique.
 *
 * A LABELS VALUE IS THE ONE THAT CAN OVERFLOW A FRAME ON ITS OWN, so it is the one that may arrive
 * in pieces (2026-12-20). A variant may state up to IOTDATA_MAX_DATA_FIELDS slots (27 here) and a
 * value is at most IOTDATA_TLV_VALUE_MAX (246), so 27 labels averaging more than eight characters
 * do not fit. The rest follows in the next frame UNDER THE SAME KEY, cut between two labels and
 * never inside one, and PARTIAL counts each piece as a record of its own. So within one report,
 * which is one PARTIAL id, a LABELS key that comes again ADDS its labels behind those it already
 * gave, in the order of `index`; in another report it REPLACES them. A reader has them all when it
 * has had every record, and can check that: there are as many labels as the IDS state slots. A list
 * that fits a frame is never split. (Until then the tail was cut at the frame's edge without a
 * word, which a reader could not tell from slots that have no name.)
 *
 * A node with no telemetry variants at all, a gateway or a relay, sends the TLV EMPTY rather than
 * omitting it: "I produce none" is an answer. And a node reports what it PRODUCES, not what its
 * compiled-in tables let it DECODE -- a gateway holds the maps of every node it reads.
 *
 * CHUNKING: a whole suite need not fit one packet, so a node emits as many keys as fit and
 * continues in the next. Each pair is self-contained -- it arrives whole or it arrives later -- but
 * for the labels that exceed a frame by themselves, as above, and the receiver merges by key. What
 * tells it that it has them ALL, or has had one of them twice, is PARTIAL, which is why there is no
 * manifest here.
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

/* THE THREE FLAVOURS, which are the key's top three bits. A flavour is a base and never a bit
   position: `0x10` is LABELS, not "bit 4", because the index occupies the low nibble beneath it. */
#define IOTDATA_NODE_VARIANT_IDS                       0x00 /* [field id:u16]*        -- what a decoder needs  */
#define IOTDATA_NODE_VARIANT_LABELS                    0x10 /* [field name NUL]*      -- per slot, advisory    */
#define IOTDATA_NODE_VARIANT_NAME                      0x20 /* [variant name NUL]     -- the variant itself    */

/* The two halves of a key. FLAVOUR_MASK is three bits wide, so the implementer's 0x80 is NOT part
   of it: a proprietary flavour is 0x80 | flavour and masks back to its own base. */
#define IOTDATA_NODE_VARIANT_FLAVOUR_MASK              0x70u
#define IOTDATA_NODE_VARIANT_INDEX_MASK                0x0Fu
/* Index 15, which no variant ever is: "every variant I produce", in a request or a rule only. */
#define IOTDATA_NODE_VARIANT_INDEX_ALL                 0x0Fu

/* WHAT A NODE ORIGINATES, as a bitmap over variants 0..14 -- bit 15 is unused because variant 15 is
   the mesh control variant and carries no telemetry.
 *
 * THIS EXISTS BECAUSE HOLDING A MAP AND PRODUCING ITS TELEMETRY ARE DIFFERENT THINGS, and VARIANT
 * reports the second. Until 2026-12-03 the builder reported every map the BUILD COMPILED, so a
 * sensor that compiles the nine-variant weather_station suite to decode its neighbours advertised
 * nine variants and produced one. A decoder is entitled to act on that: it is a wrong answer, not a
 * generous one. The relay had been given a one-map build to work around it, which made its report
 * accurate by narrowing what it could decode -- the wrong lever.
 *
 * A MASK OF 0 MEANS "I ORIGINATE NOTHING", which is a gateway, and is why iotdata_node_variant_
 * encode_none() no longer exists: it was this. There is deliberately NO "everything I compiled"
 * form any more, because that was never a meaningful answer. */
#define IOTDATA_NODE_VARIANT_PRODUCES_NONE             ((uint16_t)0u)
#define IOTDATA_NODE_VARIANT_BIT(variant_)             ((uint16_t)((uint16_t)1u << ((variant_) & IOTDATA_NODE_VARIANT_INDEX_MASK)))
#define IOTDATA_NODE_VARIANT_PRODUCES(mask_, variant_) (((mask_) & IOTDATA_NODE_VARIANT_BIT(variant_)) != 0u)

#define IOTDATA_NODE_VARIANT_KEY(flavour_, variant_)   ((uint8_t)(((flavour_) & (IOTDATA_NODE_VARIANT_FLAVOUR_MASK | 0x80u)) | ((variant_) & IOTDATA_NODE_VARIANT_INDEX_MASK)))

static inline uint8_t iotdata_node_variant_key_flavour(const uint8_t key) {
    return (uint8_t)(key & (IOTDATA_NODE_VARIANT_FLAVOUR_MASK | 0x80u));
}
static inline uint8_t iotdata_node_variant_key_index(const uint8_t key) {
    return (uint8_t)(key & IOTDATA_NODE_VARIANT_INDEX_MASK);
}
/* A key that asks about every variant rather than one. Only ever read from a SELECTION: a report
   names concrete variants, so nothing downstream of the builder has to handle it. */
static inline bool iotdata_node_variant_key_is_all(const uint8_t key) {
    return iotdata_node_variant_key_index(key) == IOTDATA_NODE_VARIANT_INDEX_ALL;
}

/* DOES THIS SELECTION WANT THIS FLAVOUR OF THIS VARIANT? The one place the wildcard is resolved,
   and otherwise exactly iotdata_node_select_has_key's contract: AN EMPTY SELECTION ADMITS
   EVERYTHING, here as everywhere else in this header.
 *
 * VARIANT USED TO BE THE EXCEPTION TO THAT RULE and is not any more (2026-12-03). An unqualified
   request answered with ENTRY alone, on the reasoning that the text is several times the size of
   the ids and nobody asking "your variant suite" wants a 2.4kbps channel filled with labels. The
   reasoning was sound and the conclusion was still wrong, because it defended against a problem
   the caller could not otherwise avoid: WITH THE NUMBER IN THE VALUE THERE WAS NO WAY TO ASK
   NARROWLY, so a stingy default was the only protection available. Now that a selection can name a
   flavour and a variant, the default follows the general principle and a caller that wants the
   cheap half asks for it. One rule, one fewer thing to remember.
 *
 * WHAT IT COSTS, AND WHERE TO PAY IT: an unqualified request of a nine-variant node is now ids,
   labels and names for all nine -- several frames, and PARTIAL's first real workout. A rule that
   wants only the ids says so in its SCOPE (base 0x0F, mask 0x01), which is where a policy decision
   belongs; it is no longer hidden in the meaning of silence. */
static inline bool iotdata_node_variant_selected(const uint8_t *const sel, const size_t sellen, const uint8_t flavour, const uint8_t variant) {
    if (sel && sellen > 0) {
        for (size_t i = 0; i < sellen; i++)
            if (iotdata_node_variant_key_flavour(sel[i]) == flavour && (iotdata_node_variant_key_is_all(sel[i]) || iotdata_node_variant_key_index(sel[i]) == variant))
                return true;
        return false;
    }
    return true;
}

/* All ones, the sentinel convention: a slot carrying nothing, and what a reader gets for any slot
   past the end of a value. */
#define IOTDATA_NODE_VARIANT_FIELD_NONE        0xFFFFu
/* The upper half of the id space is the implementer's, by the same rule as every other space. */
#define IOTDATA_NODE_VARIANT_FIELD_PROPRIETARY 0x8000u
/* Not a variant: what a malformed selection byte reads as. Variant numbers are 0..14. */
#define IOTDATA_NODE_VARIANT_NONE              0xFFu
/* FIELD_NONE was defined again here, identically. A redefinition to the same value is legal, so
   nothing complained -- and it was one edit from being two different values that still compiled. */

/* -------------------------------------------------------------------------
 * REQUEST (0x0A) and CONTROL (0x03): THE SUBJECT IS THE KEY
 *
 *   REQUEST   key: a SUBJECT   value: [ subject-specific selection ... ]
 *   CONTROL   key: a SUBJECT   value: [ action ][ subject-specific arguments ... ]
 *
 * THESE TWO TYPES DEFINE NO KEYS OF THEIR OWN, and that is the whole of it. Every other kvr type
 * has a key table below; these two have the SUBJECT SPACE instead, which is why you will not find
 * an IOTDATA_NODE_REQUEST_* or IOTDATA_NODE_CONTROL_* key constant here.
 *
 * THE THREE SCHEMES, because the shape only reads as obvious from the far side (2026-11-27):
 *
 *   1. a key DERIVED from the type as (type << 3), reserving eight keys per type
 *   2. ONE fixed key per type -- REQUEST 0x00, CONTROL 0x01 -- with [subject] leading the value
 *   3. the SUBJECT AS THE KEY, and the value is what remains after it
 *
 * (1) died of three faults, the third fatal: it spent half the system key space on eight types,
 * it COLLIDED (RECEIVE is type 0x00, so its derived request key was 0x00, which was REBOOT), and
 * it could not address the PROPRIETARY half at all -- type 0x2A derives 0x150, off the end of a
 * byte, so a vendor's own types were unrequestable, quietly contradicting the rule that the upper
 * half of every space belongs to the implementer.
 *
 * (2) was right for a day and carried a byte that was always the same byte. Once REQUEST became a
 * type of its own, the key said nothing the TLV type had not already said: a fixed key is not a
 * discriminator, it is a constant.
 *
 * (3) IS AN EXACT FIT, and that is not luck -- both spaces are a byte that halves at 0x80:
 *
 *       subject   0x00..0x3F types   0x40..0x7F system non-types   0x80..0xFF proprietary
 *       kvr key   0x00..0x7F system ............................   0x80..0xFF proprietary
 *
 * So a vendor subject is a proprietary KEY, which is what a reader that does not know it should
 * skip it as -- and the one thing (1) could not express is now expressed by the numbering itself.
 * It also closes the loop the other way: the key field is a full byte (iotdata_kvr_add takes a
 * uint8_t), so nothing was narrowed to buy this. 62 system subjects remain unspent.
 *
 * WHAT IT BOUGHT BESIDES A BYTE PER ENTRY, which is the part worth having: these two stop being
 * special cases in the selection machinery. A one-key type could only be asked WHOLESALE -- its
 * selection had its single key to narrow, which is the same answer twice -- so "what verbs do you
 * have for the mesh?" was unaskable. With the subject as the key they are ordinary kvr subjects
 * whose key window is a subject list, and the selection rules below apply to them unchanged:
 *
 *       requ version status     which of VERSION and STATUS may I ask you for?
 *       ctrl mesh               what may I tell you to do about the mesh?
 *
 * AND THE INVENTORY IS AN EMPTY VALUE. "You may ask me for VERSION" is the subject as key with no
 * value at all -- iotdata_kvr_add_flag(), which the library already had for exactly this shape.
 * The answer direction and the asking direction are the same bytes with the tail cut off, which is
 * correct: the frame's direction is what tells an offer from a request, and always was.
 *
 * WHAT IT COST, recorded because the previous scheme was chosen for it: the two types now share
 * one key space, so an entry no longer carries a redundant check that it is on the right axis. The
 * TLV type is the only discriminator, which is what the split was for. The residual risk is narrow
 * -- a decoder that routes 0x0A into the control arm reads a qualified request's first SELECTION
 * byte as an ACTION -- so the control arm asks iotdata_node_subject_has_action() rather than
 * trusting that a subject which arrived there belongs there. A stale decoder was never the worry:
 * one built before the split does not know type 0x0A and skips the whole TLV.
 *
 * AN EMPTY SELECTION is the unqualified request -- "everything you have for that subject". A
 * non-empty one is read by the subject, because each subject owns its inner protocol: STATUS reads
 * it as a scope byte, and a proprietary subject reads it however its vendor likes. A QUALIFIED
 * request had nowhere to live under (1): VERSION_REQUEST took no value, so "tell me just your
 * serial" was unsayable. It is [ VERSION ][ SERIAL ] -- key VERSION, value SERIAL.
 * ----------------------------------------------------------------------- */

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
 *
 * AND THE RANGE IS NOW LOAD-BEARING, NOT MERELY TIDY (2026-12-06). The two halves of the system
 * space answer two different questions, and which half a key is in says HOW TO READ ITS VALUE:
 *
 *   0x00..0x3F  A REPORT SUBJECT. The value is a SELECTION -- which keys, which scope, which rows.
 *   0x40..0x7F  A SUBSYSTEM. The value is [ action ][ args ] -- a verb done to the thing named.
 *
 * Before this, both lived on the same numbers: a DIAGNOSTICS report and a `clear the recorder'
 * command were both subject 0x06, and only the TLV type told them apart -- which is what TABLE 2b1
 * recorded as the cost of making the subject the key ("`stat scope=node' and `node-filters-dump'
 * are byte-for-byte identical entries"). Numbering them apart pays that cost back: one range check
 * decides how to parse a value, and the two things are different nouns because they ARE different
 * nouns. You do not clear a report; you clear the RECORDER that produces it.
 *
 * SO A SUBSYSTEM IS NAMED FOR THE THING OPERATED ON, never for the report it feeds. STORE is the
 * content store, whose report is CONTENT; RECORDER was the blackbox, whose report is DIAGNOSTICS,
 * until its verbs moved into DIAGNOSTICS itself (2026-12-21, I.88). The
 * node's own station and filter tables are NODE's, because any node that hears traffic has them and
 * they are not a mesh concept -- which is the same reasoning that put FILTERS in STATUS's any-node
 * key range rather than its mesh one.
 * ----------------------------------------------------------------------- */

#define IOTDATA_NODE_SUBJECT_NODE              0x40 /* the node itself: reboot, reset, identity, its tables */
#define IOTDATA_NODE_SUBJECT_MESH              0x41 /* the mesh: peers                                      */
/* 0x42 WAS RECORDER until 2026-12-21, the diagnostic recorder's subject. Its verbs are keys of
   DIAGNOSTICS itself now (0x10 and up, see DIAGNOSTICS keys), so that a node that keeps no recorder
   leaves no hole here (I.88). The number is free, and is not to be handed to anything else in a
   hurry: a node built before the move still reads it as the recorder. */
#define IOTDATA_NODE_SUBJECT_STORE             0x43 /* the content store, whose report is CONTENT            */
#define IOTDATA_NODE_SUBJECT_PROPRIETARY       0x80

/* THE FIRST SUBSYSTEM NUMBER, so that the range test below is a name rather than a 0x40 repeated at
   every reader. A subject BELOW it reports and is selected; one AT OR ABOVE it is told what to do. */
#define IOTDATA_NODE_SUBJECT_SUBSYSTEM         0x40

static inline bool iotdata_node_subject_is_type(const uint8_t subject) {
    return subject <= IOTDATA_TLV_TYPE_MAX;
}

/* THE SUBJECT'S NAME AND ITS INVERSE, which are also REQUEST's and CONTROL's KEY vocabulary now
   that the subject is the key. Both are DERIVED -- iotdata_node_tlv_name() for a subject that is a
   type, and only the non-type subjects are spelled here -- for the reason the type inverse below
   gives: a type added there must be addressable without anyone remembering to say so twice. They
   are declared here, beside the subjects, and defined after the names they are built from.
   The asymmetry is iotdata_node_tlv_name()'s own: every type NAMES, only a reportable one RESOLVES
   (nothing selects DISCRIMINATOR by word), so a round trip holds for every subject worth asking. */
static inline const char *iotdata_node_subject_name(const uint8_t subject);
static inline int iotdata_node_subject_from_name(const char *const want);

/* DOES THIS SUBJECT CARRY ACTIONS AT ALL -- the question asked before a value's first byte is read
   as a verb, and the protocol's own statement of which subjects are verb-bearing.
   PROPRIETARY IS ALWAYS YES: the upper half is the implementer's and we cannot know what it defines.

   IT IS A RANGE TEST NOW, AND THAT PROMOTED IT FROM A GUARD TO A DISCRIMINATOR (2026-12-06). It
   used to be a list -- NODE, MESH, STATUS, DIAGNOSTICS, CONTENT -- because three report subjects
   carried verbs as well as reports, and the comment here said what that cost: "It cannot catch a
   subject that takes both -- `stat mesh` offers scope 0x02 where STATUS's actions live -- and
   nothing but the TLV type can."

   NO SUBJECT TAKES BOTH ANY MORE. Every verb moved to a subsystem at 0x40 and above, so a report
   subject is only ever selected and a subsystem is only ever told, and the ambiguity this function
   used to apologise for cannot be constructed. A value arriving under a key below 0x40 IS a
   selection; one at or above it IS [action][args]. There is nothing left to list, which is the
   point: the numbering carries the fact, so nobody has to remember to add a line. */
static inline bool iotdata_node_subject_has_action(const uint8_t subject) {
    return subject >= IOTDATA_NODE_SUBJECT_SUBSYSTEM;
}

/* AND ITS OTHER HALF, SAID AS ITS OWN QUESTION rather than as `!has_action': a subject whose value
   is a SELECTION. The two are complementary over the whole byte and neither is the negation of the
   other to a reader -- "is this selected" and "is this told" are different sentences, and a call
   site that wants one reads badly spelled as the other. */
static inline bool iotdata_node_subject_has_selection(const uint8_t subject) {
    return subject < IOTDATA_NODE_SUBJECT_SUBSYSTEM;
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
    /* REQUEST IS REPORTABLE FOR CONTROL'S REASON, and the two halves of the old inventory are now
       the two types' own reports: a REQUEST report is what you may ASK this node for, a CONTROL
       report what you may TELL it to do, and each is one empty-valued entry per subject it admits.
       A node that answered one and not the other would be the shape TABLE 2b got wrong before the
       split -- and since each is keyed by SUBJECT, either can be asked about one subject alone. */
    case IOTDATA_NODE_TLV_REQUEST:
        return true;
    default:
        return false;
    }
}

/* -------------------------------------------------------------------------
 * ACTIONS
 *
 * An action is scoped by its SUBJECT, exactly as a key is scoped by its type and an event id by
 * the report it belongs to. NODE's `reboot` and MESH's `peers-update` cannot collide because they
 * share no namespace.
 *
 *   0x00..0x7F  the subject's own
 *   0x80..0xFF  proprietary
 *
 * EVERY ACTION IS A VERB. There is no action that assigns a value: writing one is a write, and a
 * write belongs to a mutable TYPE -- SETTINGS for the protocol's own values, CONFIG for the
 * device's. This range once had a COMMON band at 0x00..0x0F for set-trigger and get-trigger, which
 * were writes wearing a command's clothes; they are SETTINGS keys now, and the band went with them.
 *
 * AND EVERY ACTION HANGS OFF A SUBSYSTEM (0x40..0x7F), NOT OFF A REPORT TYPE (2026-12-06). Three
 * groups, and the macro prefix is the SHORTHAND rather than the subject's spelling in one case:
 *
 *   NODE      (0x40)  ACTION_NODE_*       reboot, reset, rollback, and the node's own two tables
 *   MESH      (0x41)  ACTION_MESH_*       peers
 *   STORE     (0x43)  ACTION_CONTENT_*    the content store: list, delete, validate, ota, offers
 *
 * THERE WERE FOUR until 2026-12-21: RECORDER (0x42), ACTION_DIAG_*, the blackbox's enable, clear,
 * dump and inject. Those are keys of DIAGNOSTICS itself now (I.88) -- see DIAGNOSTICS keys.
 *
 * THE SHORTHAND IS DELIBERATE AND NOT A LEFTOVER. `ACTION_CONTENT_DELETE` is a verb of the STORE
 * whose report is CONTENT. Renaming it is a sweep for no change of meaning, and it belongs with the
 * TLV-name question rather than ahead of it -- so the subject is stated here, once, and the name
 * was left alone.
 *
 * NODE'S TABLE VERBS WERE RENUMBERED, which is the one wire change in this regrouping. They were
 * scoped to STATUS and numbered from 0x00, while NODE's own verbs were ALSO numbered from 0x00 --
 * so `ACTION_NODE_REBOOT` and `ACTION_NODE_STATIONS_DUMP` were both 0x00, both spelled NODE, and
 * told apart only by which subject the caller happened to pass. Two macros one `#define` apart
 * sharing a number and a prefix is a trap with no guard on it; the groups are one group now and
 * the numbers run on from ROLLBACK.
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

/* --- RECORDER actions: RETIRED 2026-12-21 ----------------------------------------------------
 * ENABLE 0x00, CLEAR 0x01, DUMP 0x02 and INJECT 0x03 under subject 0x42 are DIAGNOSTICS' own keys
 * now, 0x10..0x13 in the same order (I.88): the recorder is told what to do in the TLV that carries
 * its records, so a node that keeps no recorder leaves no hole in REQUEST. ENABLE lost its
 * `[u8 category]` on the way, which nothing had ever read.
 *
 * THE CART WINDOW'S HISTORY IS KEPT, because the REASON is still the rule. The cart window used to be here, and
   it was never a recorder verb: it opens and closes a node's AVAILABILITY window -- the side Pi and modem a relay switches 5V to. It arrived
   as diagnostic instrumentation, travelled with the recorder's verbs when they moved onto
   subsystems, and the giveaway was that the gateway does not implement it at all. A verb no second
   implementation could be expected to have is not a protocol verb (I.18/I.6, moved 2026-12-08).
   It is now the RELAY's own application key, which is what this protocol already says an
   application verb is: the CONTROL TLV with a key the platform never looks inside. */

/* --- STORE actions (subject 0x43) ------------------------------------------------------------
 * The store's words; its REPORT is CONTENT (0x07), hence the macro prefix. A content id is 24 bits
 * (§4), so it travels as three bytes rather than borrowing the u16 a station takes -- a station is
 * 12 bits and a content id is not one. */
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
    0x06                                                     /* args: u24 id, u8 encoding, u16 expiry-m, \
                                                                u24 sig-id, name NUL-terminated         */
#define IOTDATA_NODE_ACTION_CONTENT_MANIFEST_LIST       0x07 /* the offers, to the node's own console    */
#define IOTDATA_NODE_ACTION_CONTENT_ADVERTISE           0x08 /* args: u24 id, u16 audience (0xFFF = all) */
#define IOTDATA_NODE_ACTION_CONTENT_REVOKE              0x09 /* args: u24 id -- say so, then destroy it  */
/* FORGET IS THE THIRD WAY AN OFFER GOES, and the three differ only in what they take with them:
 *
 *     forget   drop the description, KEEP the bytes, say nothing   -- an operator, here, now
 *     expire   the same, on a clock                                -- §13, and the age broom
 *     revoke   drop it, DESTROY the bytes, tell everybody          -- §3, and only for our own
 *
 * It exists because nothing else could do it. `revoke` destroys bytes and is the advertiser's to
 * use; `delete` takes the bytes and leaves the row; and until this, an offer a node had been told
 * about by somebody else could only be got rid of by WAITING -- for its expiry, the operator's
 * broom, an eviction or a better packing. A node holding a bad or unwanted offer from a neighbour
 * had no answer at all, which is exactly the node an operator is looking at when they want one. */
#define IOTDATA_NODE_ACTION_CONTENT_FORGET              0x0A /* args: u24 id -- drop the offer, keep the bytes */
/* FETCH IS THE ONLY WAY TO START A TRANSFER ON A NODE THAT SLEEPS, which is why it is a wire verb
 * and the console is not enough (2026-12-12). A relay can be told at its console because its
 * console is polled every pass of its main loop; a SENSOR's is polled only at boot and inside a
 * receive window, and reaching it externally RESETS the node -- which discards the very offer the
 * fetch would name, since a heard manifest lives in RAM. So "fetch this, now" is a question only
 * the air can ask a duty-cycled node, and the whole point of the opportunistic-transfer work is
 * two sensors being told at DIFFERENT MOMENTS.
 *
 * IT NAMES AN OFFER AND NOT A SIZE. A transfer verifies what arrives against the manifest it was
 * promised, which is the whole of what an offer is for -- so a node with no manifest for this id
 * refuses rather than inventing a size to ask for.
 *
 * ADVERTISED EVERYWHERE AND REFUSED WHERE IT CANNOT BE DONE, following OTA_APPLY exactly: a node
 * with no requester claims the action and answers with a reason. A verb that went UNKNOWN on some
 * nodes and worked on others would make the CONTROL inventory a thing a manager could not trust. */
#define IOTDATA_NODE_ACTION_CONTENT_FETCH               0x0B /* args: u24 id -- start fetching an offer we have heard */

/* --- NODE's own tables, which are NODE actions and are numbered on from ROLLBACK -------------
 * They were scoped to STATUS and numbered from 0x00, colliding with REBOOT/RESET/ROLLBACK in both
 * number and prefix -- see the regrouping note above. STATIONS is what this node HEARD and FILTERS
 * is what it was TOLD, which is why only the second has a write at all. */
#define IOTDATA_NODE_ACTION_NODE_STATIONS_DUMP          0x03 /* to the node's own console                */
#define IOTDATA_NODE_ACTION_NODE_FILTERS_DUMP           0x04 /* to the node's own console                */
/* 0x05 AND 0x06 WERE FILTERS_UPDATE AND FILTERS_CLEAR, AND ARE RETIRED (2026-12-06). The filter
   policy is SETTINGS key IOTDATA_NODE_SETTINGS_FILTER now, so changing it is a WRITE and not a verb
   -- Matt: *"now the protocol changes from action oriented to just data set/get, which is more
   appropriate, so we retire _UPDATE and ... we also retire _CLEAR. filters no longer has ANY verbs,
   its entirely data."* An entry whose action is NONE removes that row and writing the key with an
   EMPTY value clears the operator's half, so both verbs have a data form that does the same job AND
   PERSISTS -- which neither verb ever did (I.15, now resolved).
   THE NUMBERS ARE NOT REUSED. A node built before this still answers 0x05 by changing a filter it
   forgets at the next reboot, so giving 0x05 to something else would make an old node do an
   unrelated thing with a frame meant for a new one. They are left here, named, as the record. */
#define IOTDATA_NODE_ACTION_NODE_FILTERS_RETIRED_UPDATE 0x05
#define IOTDATA_NODE_ACTION_NODE_FILTERS_RETIRED_CLEAR  0x06

/* --- MESH mangement action ------------------------------------------------------------------- */
#define IOTDATA_NODE_ACTION_MESH_PEERS_UPDATE           0x00 /* args: N x { u16 station, u8 PEER_* }     */
#define IOTDATA_NODE_ACTION_MESH_PEERS_CLEAR            0x01 /* forget all, re-discover                  */
#define IOTDATA_NODE_ACTION_MESH_PEERS_DUMP             0x02 /* to the node's own console                */

/*
 * Peer vocabulary. Only NONE exists and probably only ever will -- a peer is discovered, not
 * configured, so there is nothing to insert. UPDATE still takes the batched { station, action }
 * shape rather than a bare station, purely so both tables are driven the same way.
 *
 * Forgetting a neighbour is not the same as blocking it: it may be rediscovered on the next
 * beacon. Use the filter table to keep it out.
 */
#define IOTDATA_NODE_CONTROL_MESH_PEER_NONE             0x00 /* forget it (may be rediscovered)         */

/*
 * Filter vocabulary. A filter is stated per station, and the table is a blacklist until something
 * is allowed, at which point it is a whitelist. Stations not named are left alone. To empty the
 * table use FILTERS_CLEAR, which takes a scope because "forget what I told you" and "forget what
 * you learned" are different requests.
 *
 * FILTERS is a STATUS subject rather than a MESH one, because a filter is not a mesh concept: any
 * node that hears traffic can refuse a station, and a gateway with no mesh has a filter table.
 */
#define IOTDATA_NODE_CONTROL_NODE_FILTERS_NONE          0x00 /* no filter: remove any entry for it      */
#define IOTDATA_NODE_CONTROL_NODE_FILTERS_BLOCK         0x01 /* blacklist: drop this station's frames   */
#define IOTDATA_NODE_CONTROL_NODE_FILTERS_ALLOW         0x02 /* whitelist: if any exist, only these     */

#define IOTDATA_NODE_CONTROL_NODE_FILTERS_SCOPE_ALL     0x00
#define IOTDATA_NODE_CONTROL_NODE_FILTERS_SCOPE_MANUAL  0x01 /* only entries a command put there     */
#define IOTDATA_NODE_CONTROL_NODE_FILTERS_SCOPE_AUTO    0x02 /* only entries the node added itself    */

/* One entry of any *_UPDATE argument: u16 station (big-endian) + u8 action. Shared by
   FILTERS_UPDATE and PEERS_UPDATE -- an encoder or decoder divides the argument length by this. */
#define IOTDATA_NODE_CONTROL_UPDATE_ENTRY_SIZE          3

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

#define IOTDATA_NODE_STATUS_SCOPE_NODE                  0x01 /* the node's scalars, counts included             */
#define IOTDATA_NODE_STATUS_SCOPE_MESH                  0x02 /* the mesh's scalars, counts included             */
#define IOTDATA_NODE_STATUS_SCOPE_NODE_PEERS            0x04 /* the node peers table's entries                  */
#define IOTDATA_NODE_STATUS_SCOPE_FILTERS               0x08 /* the node filters table's entries                */
#define IOTDATA_NODE_STATUS_SCOPE_MESH_PEERS            0x10 /* the nesg peers table's entries                  */
#define IOTDATA_NODE_STATUS_SCOPE_CONTENT               0x20 /* the content VOLUME group (§15)                  */
/* 0x40 IS THE LAST FREE SYSTEM SCOPE BIT. Six are spent and one remains, which is worth knowing
   before a seventh group is proposed: a group that cannot be selected on its own is a group that
   rides in NODE, and that is a one-way decision once a fleet has shipped. */
#define IOTDATA_NODE_STATUS_SCOPE_PROPRIETARY           0x80 /* a vendor's own group(s), keys 0x80..0xFF        */
/* CONTENT IS IN THE DEFAULT SET, which the table it replaced could never have been: a fixed
   handful of numbers is affordable on a cadence, and the aggregated progress pair is only an
   instrument if it arrives without being asked for. A node with no content module omits the group
   and pays nothing. The bit stays a selector, so `stat content` is still "just those numbers". */
#define IOTDATA_NODE_STATUS_SCOPE_DEFAULT               (IOTDATA_NODE_STATUS_SCOPE_NODE | IOTDATA_NODE_STATUS_SCOPE_MESH | IOTDATA_NODE_STATUS_SCOPE_CONTENT)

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
#define IOTDATA_NODE_STATUS_SPECIFIC_PERSIST            0x0001 /* the persistence health crossed a level */

/* CONFIG's scope, which is one bit and travels the same two ways every scope does: in a REQUEST,
 * selecting what to answer with, and in a RULE, selecting what an unprompted report carries.
 *
 * IT WAS DEFINED TWICE OUTSIDE THE PROTOCOL -- once in iotdata_node_runtime.h and once again as
 * `NODE_CONFIG_SCOPE_WRITTEN` in relay_node.h -- which is the same fault the audit records as S1
 * about the peers tables: a wire value living in the implementations that happen to use it, where
 * two of them can part company and the header that defines the wire says nothing. A scope is part
 * of a subject's vocabulary, so it belongs here with STATUS's. */
/* THE ROW ID SPACE, which is the wire's and so is stated here. A ROW ID IS CONFIG'S ADDRESSING UNIT:
   it is what a selection of config rows names, exactly as a key is for a kvr subject, which is why
   its width belongs with the protocol.
 *
 * IT IS A KVR KEY NOW -- EIGHT BITS (2026-12-06). It was twelve, carried in a u16 `rec` as
   [id:12][type:4], which made CONFIG the one node TLV that was not a kvr and made its addressing
   unit the one that needed a mechanism of its own: iotdata_node_select_has_id16() existed for this
   single caller, and a reporting rule's key window -- one byte of base and one of mask -- could not
   name a config row at all. One byte fixes both, and 256 rows is more than a device's own table
   wants; a vendor needing more bundles them inside a key or spends its own value space on a wider
   id of its own invention, which this protocol neither sees nor interprets.
 *
 * AND IT STILL HALVES AT THE TOP BIT, which is principle (a) and was the live question when the
   width changed. The lower half is where the platform's OFFERED blocks sit -- mesh, mqtt, bbox,
   content, stat, ddup, down, the radio, the battery -- by convention rather than reservation, the
   same standing kvr itself has: available to anyone, adopted automatically by no one. The upper half
   is the device's own and is never claimed, so an application that later adopts an offered block
   cannot find it sitting on one of its own rows.
 *
 * WHAT IT IS NOT, said because the old comment claimed otherwise and the tree disagreed: the lower
   half is not "reserved and empty". Eighty-two platform rows live there today and the apps that have
   rows of their own use 0x01..0x04. Nothing has ever been allocated above the halfway mark. */
#define IOTDATA_NODE_CONFIG_ID_MAX                      0xFFu
#define IOTDATA_NODE_CONFIG_ID_PROPRIETARY              0x80u /* the upper half of the id space is the vendor's */

#define IOTDATA_NODE_CONFIG_SCOPE_ALL                   0x00 /* the whole table (the default)   */
#define IOTDATA_NODE_CONFIG_SCOPE_WRITTEN               0x01 /* only the rows the last write named */

/* THE WORDS FOR THEM, here beside the values rather than in whichever medium wanted them first --
   the same rule the scope itself is here for. A console and a JSON command then spell the scope the
   same way because there is only one spelling (2026-11-26, with CONFIG's row selection). */
static inline const char *iotdata_node_config_scope_str(const uint8_t scope) {
    return (scope == IOTDATA_NODE_CONFIG_SCOPE_WRITTEN) ? "written" : "all";
}
static inline bool iotdata_node_config_scope_is_name(const char *const s) {
    return s && (!strcmp(s, "all") || !strcmp(s, "written"));
}
static inline uint8_t iotdata_node_config_scope_from_name(const char *const s) {
    return (s && !strcmp(s, "written")) ? (uint8_t)IOTDATA_NODE_CONFIG_SCOPE_WRITTEN : (uint8_t)IOTDATA_NODE_CONFIG_SCOPE_ALL;
}

/* --- 0x00..0x3F  any node -------------------------------------------------------------------- */

#define IOTDATA_NODE_STATUS_UPTIME_S                  0x00 /* u32 seconds, this session                       */
#define IOTDATA_NODE_STATUS_LIFETIME_S                0x01 /* u32 seconds, cumulative across boots            */
#define IOTDATA_NODE_STATUS_RESTARTS                  0x02 /* u16 boots                                       */
#define IOTDATA_NODE_STATUS_REASON                    0x03 /* u8, IOTDATA_NODE_REASON_*                       */
#define IOTDATA_NODE_STATUS_TEMPERATURE_C             0x04 /* i8 degrees C                                    */
#define IOTDATA_NODE_STATUS_SUPPLY_MV                 0x05 /* u16 millivolts                                  */
#define IOTDATA_NODE_STATUS_HEAP_FREE_BYTES           0x06 /* u32 bytes free now                              */
#define IOTDATA_NODE_STATUS_HEAP_MIN_BYTES            0x07 /* u32 bytes, lowest free seen                     */
#define IOTDATA_NODE_STATUS_ACTIVE_S                  0x08 /* u32 seconds awake this session (vs asleep)      */

#define IOTDATA_NODE_STATUS_NODE_PEERS_COUNT          0x09 /* u8 rows in the whole table                      */
#define IOTDATA_NODE_STATUS_NODE_PEERS_ENTRY          0x0A /* one row, repeated -- see below                  */
#define IOTDATA_NODE_STATUS_FILTERS_COUNT             0x0B /* u8 rows in the whole table                      */
#define IOTDATA_NODE_STATUS_FILTERS_ENTRY             0x0C /* one row, repeated -- see below                  */
/* 0x0D and 0x0E ARE RETIRED, NOT FREE. They were CONTENT_COUNT and CONTENT_ENTRY -- a 13-byte row
   per object, in a health report that therefore grew with a node's disk -- until the volume summary
   below replaced them (NOTES_CONTENT §15). They are left unassigned on purpose: a node that has not
   been reflashed still sends them, and a capture of one must decode as the thing it was rather than
   as whatever took the number. A reader that no longer knows them renders them as unknown keys,
   which is the honest answer and the one a kvr gives for free. */

#define IOTDATA_NODE_STATUS_IMAGE                     0x0F /* u8 [slot:4][state:4] -- see IMAGE below         */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_UNKNOWN       0x0  /* no opinion: not slotted, or unreadable           */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_VALID         0x1  /* confirmed; this is the image to keep             */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_PENDING       0x2  /* ON PROBATION: booted, not yet confirmed          */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_NEW           0x3  /* selected for next boot, never run                */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_INVALID       0x4  /* marked bad; rolled back from                     */
#define IOTDATA_NODE_STATUS_IMAGE_STATE_ABORTED       0x5  /* probation ended without a verdict                */
#define IOTDATA_NODE_STATUS_IMAGE_SLOT_FACTORY        0xE
#define IOTDATA_NODE_STATUS_IMAGE_SLOT_UNKNOWN        0xF

/* DOES THIS NODE RETAIN ANYTHING ACROSS A RESTART, and is it still managing to?
 *
 * The node state block is where a station id, a sequence number and a settings table live, and a
 * store that cannot write is not a thing a node can notice on its own behalf: the write path
 * refuses a partial image -- correctly -- counts the refusal, and returns a false that means
 * "nothing dirty" and "too soon" as well. So the refusal has to be REPORTED, and this is the key
 * that does it.
 *
 * VERSION says nothing about it: a node that cannot retain its SETTINGS is not a node of this
 * protocol, so there is no capability to declare. This is how the retention is DOING.
 *
 * OVERSIZE is the one worth having: the blocks a node registered do not fit its compiled ceiling,
 * so it will never persist anything, and that is knowable at startup rather than after the first
 * loss. A simulator carrying eight stations' settings against a 512-byte ceiling spent its life
 * here and said nothing. */
#define IOTDATA_NODE_STATUS_PERSIST                   0x10 /* u8, IOTDATA_NODE_STATUS_PERSIST_*               */
#define IOTDATA_NODE_STATUS_REFUSED                   0x1A /* u32 commands owned and DECLINED (I.26)          */
/* 0x1A AND NOT 0x11: the CONTENT volume group below took 0x11..0x19 inside the node group's own
   documented 0x00..0x1F range, and 0x0D/0x0E are retired rather than free. So the next number a
   node-group key may have is this one. A key is forever -- a capture outlives the firmware that
   wrote it -- so the arithmetic is written down here rather than re-derived by the next person.
   SENT EVEN WHEN ZERO, unlike supply or heap: "I have refused nothing" is a real and useful
   answer, where a zeroed battery reading is a lie. Its presence flag is for an application that
   does not track refusals at all, not for the value being uninteresting. */
#define IOTDATA_NODE_STATUS_PERSIST_NONE              0x00 /* no store: it retains nothing, by design         */
#define IOTDATA_NODE_STATUS_PERSIST_OK                0x01 /* a store, and it fits, and writes are landing    */
#define IOTDATA_NODE_STATUS_PERSIST_OVERSIZE          0x02 /* the blocks exceed the ceiling: NEVER persists   */
#define IOTDATA_NODE_STATUS_PERSIST_FAILING           0x03 /* it fits, but a write was refused anyway         */
/* THE CONTENT VOLUME, which is the one group that used to be a TABLE (NOTES_CONTENT §15). STATUS
 * answers "what shape is what this node is carrying, and is it filling up" in a FIXED number of
 * bytes; CONTENT's own TLV answers "which objects", for whoever has decided they care. A listing on
 * a cadence was never a status.
 *
 * ONE KEY PER FACT, and that is the decision rather than a formatting choice. These numbers will
 * GROW -- the transfer half will want active transfers, retries, failures, bytes moved since boot
 * -- and in a kvr a new fact is a new key that an old reader skips, where a packed record is a
 * layout two builds can disagree about. The old table had to be a record because a row REPEATS and
 * one key had to carry all of it; a summary does not repeat, so the kvr does the work it is for.
 *
 * 42 bytes, all nine, which is the point: bounded, and a tenth costs its own width.
 *
 * WHAT IS NOT HERE, because another field already says it: INCOMPLETE is OBJECTS minus COMPLETE,
 * and the nominal total size is CHUNKS_WANTED in the transfer's own unit. A second spelling of a
 * fact is a thing that can disagree with the first.
 *
 * AND THE TWO UNITS ARE DELIBERATE. Volume is BYTES, because "is the disk filling up" is a question
 * about bytes and §15's record exists to stop a chunk count standing in for a size. Progress is
 * CHUNKS, because it is read by WATCHING IT CLIMB rather than by arithmetic, and a chunk is what
 * the transfer moves -- so "14 of 112" is already in the unit RANGES and CHUNKS will speak. */
/* --- THE STATUS KEY SPACE, in blocks, because a group that grows must grow somewhere --------
       0x00..0x10   the node itself (uptime, heap, reason, tables, image, persist)
       0x11..0x3F   CONTENT. The nine volume scalars are 0x11..0x19; 0x1A..0x3F is content's own
                    room, which the transfer half will want (active transfers, retries, failures,
                    bytes moved). 0x0D/0x0E are HOLES, not free: they were CONTENT_COUNT and
                    CONTENT_ENTRY, the per-object table §15 step 4 retired, and a node on old
                    firmware still sends them.
       0x40..0x7F   the mesh
       0x80..0xFF   PROPRIETARY, a vendor's own, named by no keydef here -- see
                    IOTDATA_NODE_STATUS_KEYS_PROPRIETARY below.
   Content's block was NOT documented until 2026-12-02 and its keys sit immediately after the
   node's, which is how 0x11 came to be allocated with no room reserved behind it. The numbers do
   not move -- that would be a wire change for every deployed node -- so the block is drawn where
   they already are. */

#define IOTDATA_NODE_STATUS_CONTENT_OBJECTS           0x11 /* u8 objects this node KNOWS of -- the items scope's population */
#define IOTDATA_NODE_STATUS_CONTENT_COMPLETE          0x12 /* u8 of those, how many are whole                 */
#define IOTDATA_NODE_STATUS_CONTENT_MANIFESTS         0x13 /* u8 rows in the offers table: what it can DESCRIBE */
#define IOTDATA_NODE_STATUS_CONTENT_BYTES_HELD        0x14 /* u32 bytes actually present, summed              */
#define IOTDATA_NODE_STATUS_CONTENT_CHUNKS_HELD       0x15 /* u32 the PROGRESS pair: held against wanted,     */
#define IOTDATA_NODE_STATUS_CONTENT_CHUNKS_WANTED     0x16 /* u32 summed over every object (§15)              */
#define IOTDATA_NODE_STATUS_CONTENT_IDLE_AVG_S        0x17 /* u32 mean seconds since an object last moved     */
#define IOTDATA_NODE_STATUS_CONTENT_SPACE_FREE_BYTES  0x18 /* u32 what the store says is left                 */
#define IOTDATA_NODE_STATUS_CONTENT_PERSISTENT        0x19 /* u8 bool: does what is held survive a power cycle */

#define IOTDATA_NODE_STATUS_IMAGE_PACK(slot, state)   ((uint8_t)((((uint8_t)(slot) & 0x0Fu) << 4) | ((uint8_t)(state) & 0x0Fu)))
#define IOTDATA_NODE_STATUS_IMAGE_SLOT_OF(v)          ((uint8_t)(((uint8_t)(v) >> 4) & 0x0Fu))
#define IOTDATA_NODE_STATUS_IMAGE_STATE_OF(v)         ((uint8_t)((uint8_t)(v) & 0x0Fu))

/* --- 0x40..0x7F  the mesh ---------------------------------------------------------------------
   Was the MANAGE STATUS response. As status keys these compose with the node's own, so one STATUS
   TLV can carry both and a plain sensor simply omits the range. Counters are since boot. */

#define IOTDATA_NODE_STATUS_MESH_STATE                0x40 /* u8, IOTDATA_NODE_STATUS_MESH_STATE_*            */
#define IOTDATA_NODE_STATUS_MESH_PARENT               0x41 /* u16 station, valid iff state == JOINED          */
#define IOTDATA_NODE_STATUS_MESH_COST                 0x42 /* u8 hops to the gateway (parent cost + 1)        */
#define IOTDATA_NODE_STATUS_MESH_GENERATION           0x43 /* u16 beacon generation of the tree round we're in*/
#define IOTDATA_NODE_STATUS_MESH_PARENT_RSSI_DBM      0x44 /* i8 dBm, last heard from the parent              */
#define IOTDATA_NODE_STATUS_MESH_ACCEPTING            0x45 /* u8 bool, we advertise as a usable parent        */
#define IOTDATA_NODE_STATUS_MESH_BEACON_RX            0x46 /* u32 beacons heard                               */
#define IOTDATA_NODE_STATUS_MESH_BEACON_TX            0x47 /* u32 beacons sent                                */
#define IOTDATA_NODE_STATUS_MESH_PEER_NEW             0x48 /* u32 neighbours discovered                       */
#define IOTDATA_NODE_STATUS_MESH_REPARENT             0x49 /* u32 parent changes (better route found)         */
#define IOTDATA_NODE_STATUS_MESH_FAILOVER             0x4A /* u32 parent changes forced by loss               */
#define IOTDATA_NODE_STATUS_MESH_ORPHAN               0x4B /* u32 times left with no usable parent            */
#define IOTDATA_NODE_STATUS_MESH_RERR_RX              0x4C /* u32 route errors received                       */
#define IOTDATA_NODE_STATUS_MESH_RERR_TX              0x4D /* u32 route errors sent                           */
#define IOTDATA_NODE_STATUS_MESH_FORWARDS             0x4E /* u32 frames relayed on behalf of others          */
#define IOTDATA_NODE_STATUS_MESH_DUPLICATES           0x4F /* u32 frames dropped as already seen              */
#define IOTDATA_NODE_STATUS_MESH_PEERS_COUNT          0x50 /* u8 rows in the whole table                      */
#define IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY          0x51 /* one row, repeated -- see below                  */

/* Mesh join state (STATUS_MESH_STATE). */
#define IOTDATA_NODE_STATUS_MESH_STATE_DETACHED       0x00 /* no parent, not looking yet                      */
#define IOTDATA_NODE_STATUS_MESH_STATE_SEARCHING      0x01 /* listening for a beacon to join                  */
#define IOTDATA_NODE_STATUS_MESH_STATE_JOINED         0x02 /* have a parent and a cost                        */
#define IOTDATA_NODE_STATUS_MESH_STATE_ORPHANED       0x03 /* had a parent, lost it, searching again          */
#define IOTDATA_NODE_STATUS_MESH_STATE_GATEWAY        0x04 /* we ARE the root; cost 0                         */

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
#define IOTDATA_NODE_STATUS_NODE_PEERS_ENTRY_SIZE     12
#define IOTDATA_NODE_STATUS_STATIONS_KIND_UNKNOWN     0x00
#define IOTDATA_NODE_STATUS_STATIONS_KIND_GATEWAY     0x01
#define IOTDATA_NODE_STATUS_STATIONS_KIND_RELAY       0x02
#define IOTDATA_NODE_STATUS_STATIONS_KIND_SENSOR      0x03

/* FILTERS entry, 4 bytes: who this node is refusing, and why.
 *   [0:1] u16 station   [2] u8 action (MESH_FILTERS_BLOCK/ALLOW)   [3] u8 source (SCOPE_MANUAL/AUTO) */
#define IOTDATA_NODE_STATUS_FILTERS_ENTRY_SIZE        4

/* MESH_PEERS entry, 12 bytes: who this node could route through.
 *   [0:1] u16 station   [2:3] u16 gateway   [4] u8 cost   [5:6] u16 generation
 *   [7] i8 rssi dBm     [8:10] u24 age seconds, saturating   [11] u8 flags (MESH_PEERS_FLAG_*) */
#define IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY_SIZE     12
#define IOTDATA_NODE_STATUS_MESH_PEERS_FLAG_ACCEPTING 0x01 /* advertises itself as a usable parent  */
#define IOTDATA_NODE_STATUS_MESH_PEERS_FLAG_PARENT    0x02 /* the one we are currently routing via  */

/* THERE IS NO CONTENT ENTRY ANY MORE, and with it went the four STATE aliases and the PERSISTENT
   flag alias this header used to keep: the vocabularies were always CONTENT's own
   (IOTDATA_CONTENT_STATE_* and IOTDATA_CONTENT_INVENTORY_FLAG_*, with the codec below), and a fact
   about an object belongs to the type that owns objects. STATUS now carries the VOLUME group above
   and names no object at all (NOTES_CONTENT §15). */

#define IOTDATA_NODE_STATUS_ENTRY_MAX                 12 /* the widest entry above: a builder's scratch */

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

/* THREE, since the content table became a summary: the tables that are left are all tables of
   STATIONS, which is what a node's own status has rows about. */
#define IOTDATA_NODE_STATUS_TABLE_COUNT 3

/* In report order, which is also the order the entries are emitted in. */
static const iotdata_node_status_table_t iotdata_node_status_tables[IOTDATA_NODE_STATUS_TABLE_COUNT] = {
    { IOTDATA_NODE_STATUS_NODE_PEERS_COUNT, IOTDATA_NODE_STATUS_NODE_PEERS_ENTRY, IOTDATA_NODE_STATUS_NODE_PEERS_ENTRY_SIZE, IOTDATA_NODE_STATUS_SCOPE_NODE_PEERS },
    { IOTDATA_NODE_STATUS_FILTERS_COUNT, IOTDATA_NODE_STATUS_FILTERS_ENTRY, IOTDATA_NODE_STATUS_FILTERS_ENTRY_SIZE, IOTDATA_NODE_STATUS_SCOPE_FILTERS },
    { IOTDATA_NODE_STATUS_MESH_PEERS_COUNT, IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY, IOTDATA_NODE_STATUS_MESH_PEERS_ENTRY_SIZE, IOTDATA_NODE_STATUS_SCOPE_MESH_PEERS },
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
    return t ? t->width : 0u;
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
#define IOTDATA_NODE_REASON_UNKNOWN                    0x00
#define IOTDATA_NODE_REASON_POWER_ON                   0x01
#define IOTDATA_NODE_REASON_SOFTWARE                   0x02
#define IOTDATA_NODE_REASON_WATCHDOG                   0x03
#define IOTDATA_NODE_REASON_BROWNOUT                   0x04
#define IOTDATA_NODE_REASON_PANIC                      0x05
#define IOTDATA_NODE_REASON_DEEPSLEEP                  0x06
#define IOTDATA_NODE_REASON_EXTERNAL                   0x07
#define IOTDATA_NODE_REASON_OTA                        0x08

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

#define IOTDATA_NODE_SETTINGS_STATION                  0x00 /* u16. MUST persist: this is commissioning.        */
#define IOTDATA_NODE_SETTINGS_REPORT                   0x01 /* repeated, one per subject -- see below           */
#define IOTDATA_NODE_SETTINGS_TOTAL                    0x02 /* u8 completeness marker -- see below              */
#define IOTDATA_NODE_SETTINGS_FILTER                   0x03 /* repeated, one per filter row -- see below        */

/* -----------------------------------------------------------------------
 * SETTINGS, NESTED: CLASSES AND FORMS
 *
 * The four keys above are SETTINGS as it was first built -- the protocol's reporting cadences and
 * not much else -- and they are a flat space because there was little in it. The platform's own
 * module parameters meanwhile lived in CONFIG, which is the APPLICATION's type (see I.17), and
 * eighty-odd of them do not belong there. Moving them in flat would need eighty more keys in this
 * space, which is both unavailable and the wrong shape, so the space gains two levels instead:
 *
 *     SETTINGS value = kvr of
 *         [TOTAL][1][n]                                    about the ANSWER, not about the node
 *                                                          (and see TOTAL below: what it counts is
 *                                                          an open question once rows can split)
 *         [<class>][len][ kvr of  [FORM][1][<form>]        which realisation this is
 *                                 [<row>][len][value] ...  the rows themselves
 *                       ]
 *
 * A CLASS IS SOMETHING EVERY NODE HAS, EVEN IN DIFFERENT FORMS. That is the whole test for being
 * one, and it is Matt's: *"yes we have diag, and currently that's bbox. yes we have radio, and
 * currently that's lora/e22."* So the classes are fixed -- NODE, MESH, DIAG, POWR, GATE, RADI,
 * STOR -- and are the mandatory part of the node platform. Anything optional, however useful, is
 * the application's and stays in CONFIG: *"we provide it as an optional extra in the node platform,
 * but it's not a mandatory part of it, therefore it's not in the request/settings."*
 *
 * A FORM NAMES THE CONCRETE REALISATION, whatever kind of thing that happens to be -- a part
 * (`radi/lora-e22`), a protocol (`gate/mqtt`), a destination (`diag/bbox`, and later `diag/slog` or
 * `diag/file`), or simply a division of the class's own business (`node/down`). NO abstraction over
 * the forms is attempted and that is deliberate: *"I don't want to try and figure out an abstract
 * form that can work for all types, but rather just acknowledge that each type is whatever-it-is
 * within itself."* A reader that does not know a form skips its rows; it does not have to pretend
 * they are comparable to another form's.
 *
 * THE FORM TRAVELS AS AN ORDINARY KVR ENTRY, three bytes, and not as a bare leading byte. A bare
 * byte would have been one byte cheaper and would have broken the one property this protocol keeps
 * everywhere -- that anything carrying a kvr can be walked by anything that knows what a kvr is.
 * Encoding it in the key with a zero length was considered and declined for the same reason:
 * *"we could do a bit of trickery ... but i'm not inclined to do that 'hack'."*
 *
 * AND IT IS STICKY, which makes a class's kvr a SEQUENCE rather than a set: the FORM entry scopes
 * every row after it until the next FORM entry or the end of that kvr. So one record can carry two
 * forms of a class ([FORM=mqtt] rows [FORM=ddup] rows), which is what lets a whole `gate` read be
 * one record instead of one per form. Three consequences, each a way to get this wrong:
 *
 *   A READ-BACK MUST EMIT THE MARKER BEFORE THE ROWS IT SCOPES. Order is meaning here, where
 *   everywhere else in a kvr it is not.
 *
 *   ANYTHING THAT RE-SERIALISES MUST PRESERVE ORDER within a class record.
 *
 *   AND A SPLIT MUST RE-EMIT THE ACTIVE MARKER at the head of each piece. A class record may repeat,
 *   so a class whose rows exceed what one record or one frame can carry is sent as several -- and
 *   each of them states its own form, because scope ends with the kvr it was declared in. A second
 *   piece that omits it does not fail; its rows land on the FIRST form, silently.
 *
 * FORM 0x00 IS RESERVED AS "THE CLASS ITSELF" and is not a form a node declares. It is what an
 * inventory answer uses to say a class exists before saying anything about its rows.
 * ----------------------------------------------------------------------- */

/* THE SPACE HALVES AT 0x40 AND AGAIN AT 0x80, and the first boundary is a protocol-wide convention
   rather than this space's own arithmetic. Matt's rule, 2026-12-07: *"we should put the classes at
   0x40, on the general principle that 0x00 to 0x3f is for the node tlv, and even though we only have
   <0x10 node tlv, lets just play it future safe and leave the whole block like that."* So:
 *
 *     0x00..0x3F   keys that mean a NODE TLV, or might one day. Four are allocated (STATION, REPORT,
 *                  TOTAL, FILTER) and the rest is left alone on purpose -- the TLV types themselves
 *                  reach nowhere near 0x40, and a space that keeps the block clear can key something
 *                  BY TLV later without a renumber. REQUEST already draws the line in the same place
 *                  for the same reason: below 0x40 a subject is a report, at or above it a subsystem.
 *     0x40..0x7F   the platform's CLASSES. Sixty-four slots against seven classes.
 *     0x80..0xFF   the device's own, never claimed here, as in every other key space in this tree.
 *
 * AND THE NUMBERS AGREE WITH REQUEST'S SUBSYSTEMS DELIBERATELY (Matt, 2026-12-07): *"i think it's
 * good that we align the numbers between request and settings, so class_node being equivalent on
 * both is good."* NODE is 0x40 in both and MESH is 0x41 in both, and that is a decision rather than
 * the coincidence an earlier draft of this comment called it. The two types are then the same
 * question asked two ways about the same thing: SETTINGS says what `node` is SET TO, REQUEST says
 * what `node` is TOLD. A class block allocated once serves both.
 *
 * REQUEST HAS NOT ADOPTED THE FORM LEVEL YET and its block is not yet fully reconciled -- STORE is
 * 0x43 over there against POWR here, and RECORDER is the old name for DIAG. See I.24: the shape
 * change lands after this one, so it can reuse a walker this one has already proven, and the
 * renumber travels with it rather than twice. */
#define IOTDATA_NODE_SETTINGS_CLASS_NODE               0x40 /* the node platform itself: ident, down, report, filter */
#define IOTDATA_NODE_SETTINGS_CLASS_MESH               0x41 /* the mesh engine                                       */
#define IOTDATA_NODE_SETTINGS_CLASS_DIAG               0x42 /* diagnostics: where they go, and what is captured      */
#define IOTDATA_NODE_SETTINGS_CLASS_POWR               0x43 /* power: the supply the node runs from                  */
#define IOTDATA_NODE_SETTINGS_CLASS_GATE               0x44 /* the gateway role, in whatever protocols it speaks      */
#define IOTDATA_NODE_SETTINGS_CLASS_RADI               0x45 /* the radio, as the part it actually is                 */
#define IOTDATA_NODE_SETTINGS_CLASS_STOR               0x46 /* storage: what the node holds and serves               */
#define IOTDATA_NODE_SETTINGS_CLASS_FIRST              IOTDATA_NODE_SETTINGS_CLASS_NODE
#define IOTDATA_NODE_SETTINGS_CLASS_LAST               IOTDATA_NODE_SETTINGS_CLASS_STOR

/* THE FORM MARKER, in the key space of a CLASS's inner kvr -- not in a form's own row space, which
   is where a reservation would have been refused ("it won't work in a scenario where we might have
   more than one table inside a specific form"). At this level there is exactly one table, the forms,
   so one key says which, and the same key says it for every class -- which is what lets a walker
   that knows no class find the marker. */
#define IOTDATA_NODE_SETTINGS_FORM                     0x00 /* u8: the form the rows after it belong to */
#define IOTDATA_NODE_SETTINGS_FORM_CLASS               0x00 /* "the class itself", for an inventory     */

#define IOTDATA_NODE_SETTINGS_FORM_NODE_IDENT          0x01 /* the station, and what commissions it     */
#define IOTDATA_NODE_SETTINGS_FORM_NODE_DOWN           0x02 /* the downstream hold TTLs                 */
#define IOTDATA_NODE_SETTINGS_FORM_NODE_REPORT         0x03 /* the reporting rules, per subject         */
#define IOTDATA_NODE_SETTINGS_FORM_NODE_FILTER         0x04 /* the station filter policy                */

#define IOTDATA_NODE_SETTINGS_FORM_MESH_CONF           0x01 /* the one mesh there is, named as itself   */

#define IOTDATA_NODE_SETTINGS_FORM_DIAG_BBOX           0x01 /* a destination: the blackbox recorder     */
#define IOTDATA_NODE_SETTINGS_FORM_DIAG_CATS           0x02 /* NOT a destination: what is captured      */

#define IOTDATA_NODE_SETTINGS_FORM_POWR_BATT           0x01 /* a battery, where there is one            */

#define IOTDATA_NODE_SETTINGS_FORM_GATE_MQTT           0x01 /* a protocol                               */
#define IOTDATA_NODE_SETTINGS_FORM_GATE_DDUP           0x02 /* another protocol, beside it not under it */
#define IOTDATA_NODE_SETTINGS_FORM_GATE_STAT           0x03 /* the gateway's own publish cadences, media-agnostic */

#define IOTDATA_NODE_SETTINGS_FORM_RADI_LORA_E22       0x01 /* the part, not an interface over it       */

#define IOTDATA_NODE_SETTINGS_FORM_STOR_CONTENT        0x01 /* manifests, offers and what may be kept   */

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
 *   [1:2]   u16  period_m  -- MINUTES, for every subject, always; see THE UNITS OF A RULE below.
 *                             ON_PERIOD: the cadence. ON_CHANGE: the floor between two emissions.
 *                             AT_STARTUP, ON_UPDATE: unused.
 *   [3:4]   u16  scope     -- which PART of the subject this emission covers. The subject owns the
 *                             vocabulary AND, where it is a quantity at all, its unit: STATUS's
 *                             group bitmask, CONTENT's manifests-or-items, RECEIVE's window length
 *                             in SECONDS -- which is the one subject whose scope is a MAGNITUDE,
 *                             and the one place a rule carries two units at once.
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
 * is the number of subject records in the WHOLE answer, however many TLVs or frames it takes. Each
 * record names its own subject, so a reader needs no cursor and no ordering, only a way to know when
 * it is done.
 *
 * IT IS A RECORD LIKE ANY OTHER AND GOES OUT ONCE, in the first frame (2026-12-20; until then it was
 * meant to be repeated in every one, since a total that only the first carries cannot report the loss
 * of the first). An answer that takes several frames has PARTIAL in each of them, as the answer of any
 * other type has, and PARTIAL's own total is there whichever of them is lost.
 *
 * SO IT COUNTS ROWS, AND NOT RECORDS (decided 2026-12-07, with the nested space). Counting
 * top-level RECORDS stops working the moment a class's rows are split to fit: how many records an
 * answer takes is then decided by the packer, so the sender could not state the figure until it had
 * finished packing -- and the whole point of TOTAL is to be in the FIRST fragment. A ROW count has
 * no such problem, because it is a property of the node's data and not of how that data was
 * divided, so it is known before any packing begins.
 *
 * AND IT SUBSUMES THE OLD MEANING RATHER THAN REPLACING IT: a report record becomes one row of
 * `node/report` under the lift, so "subject records in the whole answer" and "rows in the whole
 * answer" are the same number today and stay the right number afterwards. Nothing about the
 * computation changes until there are rows that are not report records. See I.17.
 */
/* SEVEN ON THE WIRE: a trigger byte and three u16. In RAM the same rule is EIGHT, because the
   trigger is followed by a pad byte to align the first u16 -- and conflating the two is a mistake
   that parses by luck for a single rule and then misreads every list of two. The wire number is
   the one that belongs in a protocol header; sizeof() is the other one and says so itself. */
#define IOTDATA_NODE_SETTINGS_RULE_SIZE                7 /* a rule, except NONE, which is 1 */
#define IOTDATA_NODE_SETTINGS_REPORT_HEAD              1 /* the subject byte, before the rules */

/* -------------------------------------------------------------------------
 * FILTER: WHO THIS NODE WILL ACCEPT A FRAME FROM, as data rather than as a verb (2026-12-06).
 *
 *   value = N x [index:u8][station:u16][action:u8]      4 bytes an entry, N derivable from vlen
 *
 * AN ENTRY IS ADDRESSED BY ITS INDEX, and that is the whole reason the index exists. The policy was
 * a verb (FILTERS_UPDATE) carrying `{station, action}` pairs, so the only thing a manager could do
 * was restate the pairs it wanted; there was no way to say "change this one row" and no way to tell
 * a swap of one station for another from a write of both (I.14). Matt: *"it makes it more possible
 * to do discrete changes rather than having to send a whole block update. so a management station
 * can read and keep track (if it wants) the index+entry and then just individual or in group
 * delete/add as needed. i think that is more scalable at a very little cost."*
 *
 * THE INDEX SPACE HALVES AT ITS TOP BIT, WHICH IS PRINCIPLE (a) AND NOT A CONVENTION OF ITS OWN:
 *
 *   0x00..0x7F   the OPERATOR's rows: this setting, persisted, reported, writable over the air
 *   0x80..0xFF   the APPLICATION's rows, added by its own logic and never written from here
 *
 * Matt, on why that is the right split rather than a separate flag: *"the nice thing about the high
 * bit for auto entries is that it aligns with the idea that high bit is application/vendor specific,
 * because it is the application/vendor specific logic that has to decide why to add an auto
 * entry."* So the index CARRIES the manual/auto distinction instead of a byte beside it agreeing
 * with it -- which is also why STATUS's filter entry spends its fourth byte on the index now and
 * not on a `source` that could contradict it.
 *
 * WRITING IT:
 *   - action NONE (0x00) CLEARS the row at that index. The vocabulary already had this word -- NONE
 *     has always meant "no filter: remove any entry for it" -- so a per-entry delete needed no new
 *     action, only an address to apply it to.
 *   - action BLOCK or ALLOW SETS the row at that index, replacing whatever was there.
 *   - an EMPTY value clears every row in the operator's half. It does NOT touch the application's:
 *     the upper half is never claimed from here, exactly as a proprietary key is not, so "forget
 *     what you learned" stays the application's own business and has no wire form. That is what
 *     retiring FILTERS_CLEAR costs, and it is the cost of the principle being real.
 *   - an entry naming an index at 0x80 or above is IGNORED, not refused, which is the same
 *     ignore-unknown rule every other key follows. The report afterwards says what took.
 *
 * READING IT back returns the operator's rows only, for the same reason: the application's rows are
 * reported by STATUS, where they are OBSERVATION, and a settings read that returned them would let
 * a read-modify-write turn what a node learned into policy it must now keep.
 */
#define IOTDATA_NODE_SETTINGS_FILTER_ENTRY_SIZE        4
#define IOTDATA_NODE_SETTINGS_FILTER_INDEX_PROPRIETARY 0x80u

/* -------------------------------------------------------------------------
 * THE UNITS OF A RULE, and the decision about where they live (E3).
 *
 * The audit's finding was that SETTINGS is the one TLV whose units are nowhere on the wire:
 * everywhere else the unit is in the KEY NAME -- UPTIME_S, SUPPLY_MV, TEMPERATURE_C,
 * HEAP_FREE_BYTES -- while a rule packs four fields behind one key, of which `period` is MINUTES
 * and `scope`, where RECEIVE owns it, is SECONDS. One rule, two units, neither of them named.
 *
 * DECIDED 2026-11-25: THE WIRE DOES NOT CARRY A UNIT CODE. Four reasons, and the first is the one
 * that settles it:
 *
 *   A FIXED UNIT IS STRONGER THAN A SELF-DESCRIBING ONE. `period` is minutes for every subject,
 *   always. A per-rule unit code would make that a SENDER'S CHOICE -- two implementations could
 *   then write the same cadence two ways, and each would have to read both. The ambiguity the
 *   finding is about would become legal instead of being removed.
 *
 *   `scope` IS NOT A QUANTITY. For STATUS it is a group bitmask, for CONTENT a selector, for
 *   VARIANT a want mask; only RECEIVE's is a duration. A unit field would be meaningless for most
 *   subjects, and a reader has to consult the subject to know what `scope` MEANS before its unit
 *   can matter -- so the unit never was the thing standing between a reader and the field.
 *
 *   IT WOULD COST BYTES OR BITS ON AN LPWAN for a fact that never varies, and the one value it
 *   could legally hold is the one implied today.
 *
 *   AND IT WOULD NOT BE CHECKABLE. A unit code is data; a fixed unit can be a constant that every
 *   conversion in the tree is written in terms of, which is what the two below are for.
 *
 * SO THE UNIT LIVES IN THE NAME, as it does everywhere else in this protocol, and the names are:
 * the FIELD's (`period_m` in the rule struct), the ACCESSOR's (iotdata_node_settings_window_s(),
 * which is the only sanctioned route to RECEIVE's window), and this pair -- so that "a period is
 * minutes" is a number the code is written in terms of rather than a literal 60 in five places and
 * a sentence in a comment. A change here would break every conversion loudly, which is the whole
 * point of the discipline.
 * ----------------------------------------------------------------------- */
#define IOTDATA_NODE_SETTINGS_PERIOD_UNIT_S            60u    /* a rule's `period` is MINUTES: this many seconds */
#define IOTDATA_NODE_SETTINGS_PERIOD_UNIT_MS           60000u /* ...and this many milliseconds, for a tick clock */

/* ONE TRIGGER PER RULE, so this is an ENUM and not a bitmask -- which is what makes a u8 enough.
   As a per-subject mask it had to be u16: under the system/proprietary rule a u8 yields exactly
   four system bits and the four this began with would have filled it on the day it shipped (the
   fifth, ON_UPDATE, came on 2026-12-20). As one-per-rule there are 0x00..0x7F to grow into and 0x80
   up for the implementer, which never fills. A subject that reports at startup AND on a period is
   two rules, and says more that way, because the two can carry different scopes. */
#define IOTDATA_NODE_TRIGGER_NONE                      0x00 /* no rule here. On the wire, a one-byte rule.      */
#define IOTDATA_NODE_TRIGGER_AT_STARTUP                0x01 /* once, at boot; `period` unused                   */
#define IOTDATA_NODE_TRIGGER_ON_PERIOD                 0x02 /* on a cadence; `period` says how often            */
#define IOTDATA_NODE_TRIGGER_ON_CHANGE                 0x03 /* a value that was X is now Y; `period` is a floor */
#define IOTDATA_NODE_TRIGGER_ON_EVENT                  0x04 /* something happened; `specific` says which        */
#define IOTDATA_NODE_TRIGGER_ON_UPDATE                 0x05 /* once, after the software changed; `period` unused */
#define IOTDATA_NODE_TRIGGER_PROPRIETARY               0x80 /* 0x80 and up is the implementer's                 */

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
 *   ON_UPDATE    (unused)          the SCHEDULER, at the first     WORKS, since 2026-12-20. An
 *                                  start with other software       update is any change of what
 *                                  than the node last reported     runs: over the air, by cable,
 *                                  for. Spread as AT_STARTUP is    or back to the one before. Not
 *                                                                  a startup on every node: a
 *                                                                  sensor's is its cold boot only.
 *                                                                  A subject owed both, with the
 *                                                                  same scope, is sent once.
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
 * TABLE 2a: THE SUMMARY -- one line per subject, and nothing else
 *
 * READ THIS ONE FIRST. TABLE 2b below says WHY each cell is what it is, which is most of what a
 * reader of this header needs and none of what a reader WRITING a request needs. This is the
 * latter: the shape, per subject, with no argument attached.
 *
 * THE ONE RULE THE WHOLE TABLE IS AN APPLICATION OF: every subject has an ADDRESSING UNIT -- the
 * thing one element of a selection names -- and a REQUEST's selection is a LIST of those units at
 * that unit's own width. A subject that also has a coarser SCOPE puts it first. That is why the
 * mechanism is not "kvr only": kvr subjects address by KEY and so their unit is one byte, CONFIG
 * addresses by ROW ID and so its unit is two, CONTENT by OBJECT ID and so its unit is three.
 *
 * AND A RULE'S `scope` HOLDS ONE OR THE OTHER, NEVER BOTH: a KEY WINDOW for a subject whose scope
 * has no other meaning, or that subject's own coarse scope. It is a fixed u16 and cannot hold a
 * list, so a subject with a scope of its own narrows a RULE by the scope alone and takes its
 * elements only in a REQUEST. See THE COARSEST SELECTOR after TABLE 2b.
 *
 *   subject      unit         a RULE's `scope' is        `specific' is       a REQUEST reads
 *   -----------  -----------  -------------------------  ------------------  ------------------
 *   RECEIVE      key, u8      the WINDOW LENGTH, SECS    accepted KINDS      [key]*
 *   0x00                      (not a selector; the rule never fires at all)
 *   VERSION      key, u8      a KEY WINDOW               --                  [key]*
 *   VARIANT      key, u8      a KEY WINDOW               --                  [key]*
 *   CONTROL      SUBJECT, u8  a KEY WINDOW               --                  [subject]*
 *   REQUEST      SUBJECT, u8  a KEY WINDOW               --                  [subject]*
 *   0x0A, 0x03               (their key IS a subject, so the window addresses subjects: a base of
 *                            0x40 and a mask of 0b11 is {NODE, MESH}, which is how a RULE narrows
 *                            an inventory to one subject -- see THE SUBJECT IS THE KEY)
 *   STATUS       key, u8      a GROUP mask               PERSIST             [scope][key]*
 *   CONFIG       row id, u16  ALL | WRITTEN              --                  [scope][id:u16]*
 *   DIAGNOSTICS  key, u8      a SEVERITY FLOOR [tbd]     a CATEGORY [tbd]    [key]*  (see below)
 *   CONTENT      object, u24  manifests | items          a KIND              [scope][id:u24]*
 *   DISCRIM.     --           n/a -- not reportable      n/a                 n/a
 *   SETTINGS     key, u8      a KEY WINDOW               --                  [key]*
 *   0x20..0x3E   the implementer's, in whichever of these shapes suits the subject
 *
 * A KEY WINDOW is [base:u8][mask:u8]: bit N of the low byte is key `base + N`, and a mask of 0 is
 * every key. An EMPTY selection is every element, with NO exceptions -- VARIANT was the one, and
 * stopped being it on 2026-12-03 when its key gained a variant index to narrow by instead.
 * VARIANT's keys are [flavour:3][variant:4], so a window addresses one flavour's variants: a base
 * of 0x10 with a mask of 0b111 is the labels of variants 0, 1 and 2, and index 15 is all of them.
 *
 * DIAGNOSTICS TOOK NO SELECTION until 2026-12-21, and that was no omission while its keys were TYPE
 * and DATA alone: TYPE is the HEADER that says what the DATA is, so narrowing to one of them yielded
 * records with no statement of what they are, or a statement over nothing. Its SETTINGS (0x2*) are
 * parts of their own (I.88), so it takes a key list now as every kvr subject does -- and TYPE is not
 * one of the parts: it leads every answer, whatever was named. DATA names the records. An empty
 * selection is TYPE, the settings and the records. What a RULE would narrow by is still the severity
 * floor and the category, and both are still [NOT DEFINED YET] (I.86(g)).
 *
 * ---------------------------------------------------------------------------------------
 * TABLE 2b: PER SUBJECT -- the scope and specific vocabularies, what is seeded, and WHY
 *
 * `seeded` is what iotdata_node_settings_defaults() installs. Anything not seeded can still be set
 * by a manager; the column says what a node does out of the box, not what it permits.
 *
 *   subject      scope                        specific                    seeded
 *   -----------  ---------------------------  --------------------------  ----------------------
 *   RECEIVE      the WINDOW LENGTH, SECONDS   the ACCEPTED CONTENT KINDS: on-period:360m/5
 *   0x00         -- a MAGNITUDE, not a mask,  a bitmask over              (and the RULE NEVER FIRES:
 *                and the one scope that is    IOTDATA_CONTENT_KIND_*,     a window SPECIFICATION is
 *                not a selector. So it does   0 meaning "anything".       not a request to report)
 *                NOT project to a key list,   SENT, RECEIVED AND STORED
 *                and RECEIVE's rule is not a  since 2026-11-25; nothing
 *                report rule at all.          ACTS on it yet, which is
 *                                             the transfer's work.
 *                A REQUEST still takes a key  It was specified as a mask
 *                LIST like any kvr subject,   over TLV TYPES and is not:
 *                and is answered since        the finest a type mask can
 *                2026-11-26 -- H1, CLOSED,    say about content is
 *                and it took BOTH halves: a   "CONTENT, or not", and a
 *                builder, and the scheduler   firmware image and a
 *                skipping the rule. A builder thumbnail are both CONTENT.
 *                ALONE turned every node's    The whole point of
 *                window into a six-hourly     narrowing a window is
 *                report that also took the    "firmware six-hourly,
 *                one frame a tick STATUS      thumbnails every window",
 *                wanted, which is why it sat  which is two rules with
 *                open for a generation.       two masks and needs a KIND.
 *                                             The TLV-type mask keeps its
 *                                             own RECEIVE key and stays
 *                                             an announcement-time
 *                                             statement.
 *   VERSION      A KEY WINDOW:                -- none defined             at-startup, on-update
 *   0x01         [base:u8][mask:u8], so       (a change rule would have
 *                0x0008 is "just the          nothing to say: an identity
 *                serial" and 0 is all six.    changes at an update, and
 *                SINCE 2026-11-26, and the    that has a trigger of its
 *                row used to read "none       own, ON_UPDATE)
 *                defined (an identity has
 *                no parts)", which was
 *                wrong twice over: an
 *                identity has SIX parts,
 *                and this header's own
 *                CONTROL section already
 *                promised "[ VERSION ]
 *                [ SERIAL ]" while nothing
 *                could send or read it.
 *   VARIANT      A KEY WINDOW, whose          -- none defined             at-startup
 *   0x02         mask at base 0 is what
 *                WANT_ENTRY and _WANT_NAMES
 *                have always been (`1u <<
 *                KEY`), so those macros
 *                stay literally true. OWED:
 *                the WIRE selection is
 *                still read as that mask
 *                rather than as a key LIST,
 *                so `request(VARIANT,
 *                NAMES)' -- which this
 *                header documents two
 *                sections up -- travels as
 *                key 0x01 and is read as
 *                WANT_ENTRY, answering with
 *                the wrong one of the two.
 *                Nothing sends a VARIANT
 *                selection yet, so it is
 *                latent; it is VARIANT's
 *                own walk step to close.
 *   CONTROL      A KEY WINDOW over SUBJECTS:  -- none defined             (nothing)
 *   REQUEST      which of the subjects this   (see TABLE 1 on hot-plug)
 *   0x03, 0x0A   node admits. REQUEST is
 *                what you may ASK it for,
 *                CONTROL what you may TELL
 *                it to do, and each answers
 *                one EMPTY-VALUED entry per
 *                subject.
 *                THIS ROW HAS BEEN WRONG
 *                TWICE AND THE REASON IS THE
 *                SAME BOTH TIMES -- it read
 *                "none defined (an inventory
 *                has no parts)", then (from
 *                2026-11-26) "exactly two",
 *                naming the two keys of the
 *                one CONTROL type. An
 *                inventory's parts are the
 *                SUBJECTS it lists, and were
 *                all along; counting the
 *                AXES as the parts was the
 *                error, and the split that
 *                made them two types left
 *                one part each, which is the
 *                shape that made it obvious.
 *                Since the subject is the
 *                key, `ctrl mesh' and
 *                `requ version status' are
 *                the narrowings, and they
 *                need no vocabulary of their
 *                own: the subject names ARE
 *                the words.
 *   STATUS       STATUS_SCOPE_* bitmask:      STATUS_SPECIFIC_PERSIST:    on-period:360m,
 *   0x04         NODE|MESH|PEERS|FILTERS|     the persistence health      on-change:1m
 *                MESH_PEERS|CONTENT           crossed a level. A STATUS   /NODE/PERSIST
 *                                             on-change rule MUST name
 *                THE ONE SUBJECT WITH BOTH    a fact: a status changes
 *                a scope and keys, because    continuously and a rule
 *                six GROUPS are a coarser     on all of it is a cadence
 *                unit than forty KEYS. So a   with extra steps.
 *                REQUEST reads
 *                `[scope][key]*', reading
 *                the keys from sel + 1,
 *                while a RULE narrows by
 *                the scope ALONE -- the
 *                coarsest-selector rule
 *                stated below. The keys are
 *                SINCE 2026-11-26; the
 *                scope is unchanged, and a
 *                scope-only request behaves
 *                exactly as it always did.
 *   CONFIG       CONFIG_SCOPE_ALL |           -- none defined             on-change:0m/WRITTEN
 *   0x05         CONFIG_SCOPE_WRITTEN         (a row id would be a        (the rows that moved,
 *                                             natural one)                not the whole table)
 *   DIAGNOSTICS  a SEVERITY FLOOR             a CATEGORY or SOURCE        (nothing)
 *   0x06         -- "errors and worse" is     -- which subsystem or
 *                which PART of the record     sensor produced it, which
 *                stream, so it is the scope   is a kind WITHIN that
 *                [NOT DEFINED YET]            [NOT DEFINED YET]
 *   CONTENT      manifests | items -- and     a KIND: IOTDATA_CONTENT_    (nothing)
 *   0x07         the distinction matters,     KIND_*, DEFINED 2026-11-25
 *                because HOLDING content is   with RECEIVE's window mask,
 *                not OFFERING it              which selects over the same
 *                [NOT DEFINED YET]            vocabulary. A MANIFEST does
 *                                             not state an object's kind
 *                                             yet, so nothing can match
 *                                             one: NOTES_CONTENT carries
 *                                             that as the transfer's work.
 *   DISCRIM.     n/a -- not reportable        n/a                         n/a
 *   0x08
 *   SETTINGS     A KEY WINDOW, whose          -- none defined             on-change:0m
 *   0x09         mask at base 0 is what
 *                "STATION | REPORT" always
 *                described. The WIRE
 *                selection has been a key
 *                LIST since it was written,
 *                and is what the general
 *                rule was generalised FROM.
 *
 *   0x20..0x3E   the implementer's            the implementer's           n/a
 *   vendor       -- and this is what the two escape hatches are FOR. A vendor subject gets a
 *                persisted rule table, four triggers, rate limiting, coalescing and paging for the
 *                price of a builder, a dirty flag and one notify call, with nothing to register in
 *                this header. If that is not true of it, the MECHANISM is wrong, not the subject.
 *
 * FOUR VOCABULARIES ARE NOT DEFINED YET and are marked so rather than left blank, because an
 * undefined vocabulary and an empty one are different: a subject marked NOT DEFINED YET is one
 * where the question arises and nobody has answered it. There is no longer a subject where the
 * question does not arise -- the parenthetical here used to be "an inventory of actions has no
 * parts", which is the error TABLE 2b's inventory row records twice over.
 *
 * AND A SCOPE THAT IS A KEY WINDOW IS NOT A SEPARATE VOCABULARY, which is the 2026-11-26 change:
 * where a kvr subject's parts ARE its keys, the key table is the vocabulary and the window needs
 * nothing registered here. VERSION, VARIANT and SETTINGS are all that shape -- and so are REQUEST
 * and CONTROL since 2026-11-27, whose key table is the SUBJECT SPACE rather than a table of their
 * own, which changes where the words come from and nothing about the mechanism.
 *
 * THE COARSEST SELECTOR -- THE RULE THAT DECIDES WHICH: A RULE NARROWS BY THE SUBJECT'S COARSEST
 * SELECTOR. Where a subject
 * owns a unit coarser than a key -- STATUS's groups, CONFIG's ALL/WRITTEN, CONTENT's
 * manifests-or-items, RECEIVE's window length -- THAT is what its `scope` holds, and keys are a
 * REQUEST-only narrowing for it (`[scope][key]*`, reading the keys from sel + 1). Where the subject
 * has no coarser unit, the keys are all there is to narrow by and `scope` is the window.
 *
 * This is not a limitation dressed as a principle, and the reason is worth stating: rule-level key
 * narrowing matters LEAST exactly where it is unavailable. The subjects with a coarser unit are the
 * BIG ones, and the coarse unit is the right granularity for an unprompted recurring report --
 * "the node group every six hours" is a sentence somebody means, while "supply_mv and heap_free
 * every six hours" is shaving a frame that was already small. The subjects without one are small
 * enough that one window covers them whole.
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
    case IOTDATA_NODE_TRIGGER_ON_UPDATE:
        return "on-update";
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
    for (uint8_t t = IOTDATA_NODE_TRIGGER_AT_STARTUP; want && t <= IOTDATA_NODE_TRIGGER_ON_UPDATE; t++) {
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
 * THE CLASS AND FORM VOCABULARY
 *
 * Here and not in the settings module, for the same reason every other key name is here: the
 * GATEWAY needs these names and compiles none of the node's modules. A name table is what turns a
 * byte off the air into something an operator can read, and what turns what they typed back into a
 * byte -- so both directions are driven off ONE table per class and there is no second list to
 * drift. The hard way to learn that is a key defined with no row in its table, which renders as hex
 * on one side and resolves to nothing on the other; it has happened once in this tree already.
 *
 * THE ROW LEVEL IS DELIBERATELY NOT HERE. A row's name, width, bounds and validator belong to the
 * table the application spliced together at build time, which is CONFIG's X-macro and is the
 * platform's. So this header resolves `diag/bbox` and stops: the third component is looked up by
 * whoever holds the rows. That split is the layering, not an omission -- the library knows the
 * protocol's shape, the platform knows what a particular node is made of.
 * ------------------------------------------------------------------------- */

typedef struct {
    uint8_t id;
    const char *name;
} iotdata_node_settings_named_t;

static const iotdata_node_settings_named_t iotdata_node_settings_classes[] = {
    { IOTDATA_NODE_SETTINGS_CLASS_NODE, "node" }, { IOTDATA_NODE_SETTINGS_CLASS_MESH, "mesh" }, { IOTDATA_NODE_SETTINGS_CLASS_DIAG, "diag" }, { IOTDATA_NODE_SETTINGS_CLASS_POWR, "powr" },
    { IOTDATA_NODE_SETTINGS_CLASS_GATE, "gate" }, { IOTDATA_NODE_SETTINGS_CLASS_RADI, "radi" }, { IOTDATA_NODE_SETTINGS_CLASS_STOR, "stor" },
};

static const iotdata_node_settings_named_t iotdata_node_settings_forms_node[] = {
    { IOTDATA_NODE_SETTINGS_FORM_NODE_IDENT, "ident" },
    { IOTDATA_NODE_SETTINGS_FORM_NODE_DOWN, "down" },
    { IOTDATA_NODE_SETTINGS_FORM_NODE_REPORT, "report" },
    { IOTDATA_NODE_SETTINGS_FORM_NODE_FILTER, "filter" },
};
static const iotdata_node_settings_named_t iotdata_node_settings_forms_mesh[] = {
    { IOTDATA_NODE_SETTINGS_FORM_MESH_CONF, "conf" },
};
static const iotdata_node_settings_named_t iotdata_node_settings_forms_diag[] = {
    { IOTDATA_NODE_SETTINGS_FORM_DIAG_BBOX, "bbox" },
    { IOTDATA_NODE_SETTINGS_FORM_DIAG_CATS, "cats" },
};
static const iotdata_node_settings_named_t iotdata_node_settings_forms_powr[] = {
    { IOTDATA_NODE_SETTINGS_FORM_POWR_BATT, "batt" },
};
static const iotdata_node_settings_named_t iotdata_node_settings_forms_gate[] = {
    { IOTDATA_NODE_SETTINGS_FORM_GATE_MQTT, "mqtt" },
    { IOTDATA_NODE_SETTINGS_FORM_GATE_DDUP, "ddup" },
    { IOTDATA_NODE_SETTINGS_FORM_GATE_STAT, "stat" },
};
/* The part, spelled as the part. Longer than four characters, and that is the right trade: a name
   that says `lora` would be a claim about a family this tree has not made portable, and one that
   said `radio` would say nothing at all. */
static const iotdata_node_settings_named_t iotdata_node_settings_forms_radi[] = {
    { IOTDATA_NODE_SETTINGS_FORM_RADI_LORA_E22, "lora-e22" },
};
static const iotdata_node_settings_named_t iotdata_node_settings_forms_stor[] = {
    { IOTDATA_NODE_SETTINGS_FORM_STOR_CONTENT, "content" },
};

/* The forms of one class, or NULL for a key that is not a class. The count comes out with them, so
   a caller can enumerate without a sentinel row and without knowing any class by name. */
static inline const iotdata_node_settings_named_t *iotdata_node_settings_forms(const uint8_t class_, size_t *const count) {
#define IOTDATA_NODE_SETTINGS_FORMS_RET(t) \
    do { \
        if (count) \
            *count = sizeof(t) / sizeof((t)[0]); \
        return (t); \
    } while (0)
    switch (class_) {
    case IOTDATA_NODE_SETTINGS_CLASS_NODE:
        IOTDATA_NODE_SETTINGS_FORMS_RET(iotdata_node_settings_forms_node);
    case IOTDATA_NODE_SETTINGS_CLASS_MESH:
        IOTDATA_NODE_SETTINGS_FORMS_RET(iotdata_node_settings_forms_mesh);
    case IOTDATA_NODE_SETTINGS_CLASS_DIAG:
        IOTDATA_NODE_SETTINGS_FORMS_RET(iotdata_node_settings_forms_diag);
    case IOTDATA_NODE_SETTINGS_CLASS_POWR:
        IOTDATA_NODE_SETTINGS_FORMS_RET(iotdata_node_settings_forms_powr);
    case IOTDATA_NODE_SETTINGS_CLASS_GATE:
        IOTDATA_NODE_SETTINGS_FORMS_RET(iotdata_node_settings_forms_gate);
    case IOTDATA_NODE_SETTINGS_CLASS_RADI:
        IOTDATA_NODE_SETTINGS_FORMS_RET(iotdata_node_settings_forms_radi);
    case IOTDATA_NODE_SETTINGS_CLASS_STOR:
        IOTDATA_NODE_SETTINGS_FORMS_RET(iotdata_node_settings_forms_stor);
    default:
        if (count)
            *count = 0;
        return NULL;
    }
#undef IOTDATA_NODE_SETTINGS_FORMS_RET
}

/* A CLASS KEY, OR NOT ONE. Asked as a predicate rather than written out as a range comparison at
   each site, because the two halves of the space are a protocol rule and not an arithmetic
   coincidence -- and because a device's own class (0x80 and up) must answer false here without
   every caller having to remember why. */
static inline bool iotdata_node_settings_key_is_class(const uint8_t key) {
    return iotdata_node_settings_forms(key, NULL) != NULL;
}

static inline const char *iotdata_node_settings_class_name(const uint8_t class_) {
    for (size_t i = 0; i < sizeof(iotdata_node_settings_classes) / sizeof(iotdata_node_settings_classes[0]); i++)
        if (iotdata_node_settings_classes[i].id == class_)
            return iotdata_node_settings_classes[i].name;
    return NULL;
}

static inline const char *iotdata_node_settings_form_name(const uint8_t class_, const uint8_t form) {
    size_t n = 0;
    const iotdata_node_settings_named_t *const t = iotdata_node_settings_forms(class_, &n);
    for (size_t i = 0; t != NULL && i < n; i++)
        if (t[i].id == form)
            return t[i].name;
    return NULL;
}

/* Name to byte, for both levels. `len` rather than a NUL lets a caller hand over one component of a
   path it has not copied out -- `diag/bbox` is resolved by pointing at each piece in turn, with no
   buffer and no truncation to get wrong. Returns 0, which is a class key no space allocates and the
   form reserved for "the class itself", so a failed lookup cannot be mistaken for a real one. */
static inline uint8_t iotdata_node_settings_class_by_name(const char *const name, const size_t len) {
    for (size_t i = 0; name != NULL && i < sizeof(iotdata_node_settings_classes) / sizeof(iotdata_node_settings_classes[0]); i++)
        if (strlen(iotdata_node_settings_classes[i].name) == len && strncmp(iotdata_node_settings_classes[i].name, name, len) == 0)
            return iotdata_node_settings_classes[i].id;
    return 0u;
}

static inline uint8_t iotdata_node_settings_form_by_name(const uint8_t class_, const char *const name, const size_t len) {
    size_t n = 0;
    const iotdata_node_settings_named_t *const t = iotdata_node_settings_forms(class_, &n);
    for (size_t i = 0; t != NULL && name != NULL && i < n; i++)
        if (strlen(t[i].name) == len && strncmp(t[i].name, name, len) == 0)
            return t[i].id;
    return 0u;
}

/* -------------------------------------------------------------------------
 * A PATH: `class[/form[/row]]`
 *
 * One grammar, parsed in one place, so what an operator types at a console, what a gateway puts in
 * a command and what a node prints back are the same three words in the same order. The ROW is
 * returned UNRESOLVED -- a pointer into the caller's own string -- because this header does not hold
 * the row table; see the note above. A path naming only a class, or only a class and a form, is not
 * an error but a NARROWING, which is what a read asks with.
 * ------------------------------------------------------------------------- */

#define IOTDATA_NODE_SETTINGS_PATH_SEP '/'

typedef struct {
    uint8_t class_;  /* never 0 on success                                                   */
    uint8_t form;    /* FORM_CLASS when the path stopped at the class                        */
    const char *row; /* NULL when the path stopped at or above the row                        */
    size_t row_len;
} iotdata_node_settings_path_t;

static inline bool iotdata_node_settings_path_parse(const char *const path, iotdata_node_settings_path_t *const out) {
    if (path == NULL || out == NULL)
        return false;
    *out = (iotdata_node_settings_path_t){ 0 };
    const char *p = path, *e = strchr(p, IOTDATA_NODE_SETTINGS_PATH_SEP);
    size_t n = (e != NULL) ? (size_t)(e - p) : strlen(p);
    if ((out->class_ = iotdata_node_settings_class_by_name(p, n)) == 0u)
        return false; /* not a class: nothing below it can be resolved either */
    if (e == NULL)
        return true; /* `diag` -- the whole class */
    p = e + 1;
    e = strchr(p, IOTDATA_NODE_SETTINGS_PATH_SEP);
    n = (e != NULL) ? (size_t)(e - p) : strlen(p);
    if ((out->form = iotdata_node_settings_form_by_name(out->class_, p, n)) == 0u)
        return false; /* a form this class does not have: refuse rather than widen to the class */
    if (e == NULL)
        return true; /* `diag/bbox` -- the whole form */
    out->row = e + 1;
    out->row_len = strlen(out->row);
    return out->row_len > 0u; /* a trailing separator named a row and then did not */
}

/* One bounded append, written out by hand because THIS HEADER HAS NO <stdio.h> and is not going to
   acquire one for a path: the only other formatter here is a macro (IOTDATA_NODE_STR_APPEND) for
   exactly that reason -- a macro body costs the includer nothing until it is used, an inline
   function's does not. Always leaves room for the terminator. */
static inline size_t __iotdata_node_path_cat(char *const buf, const size_t size, size_t at, const char *s) {
    for (; s != NULL && *s != '\0' && at + 1u < size; s++)
        buf[at++] = *s;
    return at;
}

/* The same path, written out. `row` is the caller's name for the third component, or NULL to stop at
   the form; a form this class does not have prints as the class alone, so a path is never printed
   with a component that would not parse back. An unknown class prints as hex -- honest, rather than
   guessed at, which is the rule everywhere else a key has no name. */
static inline const char *iotdata_node_settings_path_fmt(const uint8_t class_, const uint8_t form, const char *const row, char *const buf, const size_t size) {
    if (buf == NULL || size == 0u)
        return "";
    size_t at = 0u;
    const char *const cn = iotdata_node_settings_class_name(class_);
    if (cn == NULL) {
        const char hex[] = "0123456789ABCDEF";
        const char h[5] = { '0', 'x', hex[(class_ >> 4) & 0x0Fu], hex[class_ & 0x0Fu], '\0' };
        at = __iotdata_node_path_cat(buf, size, at, h);
    } else {
        at = __iotdata_node_path_cat(buf, size, at, cn);
        const char *const fn = iotdata_node_settings_form_name(class_, form);
        if (fn != NULL) {
            if (at + 1u < size)
                buf[at++] = IOTDATA_NODE_SETTINGS_PATH_SEP;
            at = __iotdata_node_path_cat(buf, size, at, fn);
            if (row != NULL) {
                if (at + 1u < size)
                    buf[at++] = IOTDATA_NODE_SETTINGS_PATH_SEP;
                at = __iotdata_node_path_cat(buf, size, at, row);
            }
        }
    }
    buf[at] = '\0';
    return buf;
}

/* The longest path this vocabulary can produce, plus its terminator, so a caller's buffer is sized
   by the tables rather than by a number somebody guessed: 4 for a class, 8 for the longest form
   (`lora-e22`), two separators, and a row name's own ceiling. */
#define IOTDATA_NODE_SETTINGS_PATH_MAX 64

/* -------------------------------------------------------------------------
 * WALKING A CLASS RECORD, with the form marker applied
 *
 * ONE implementation of the sticky rule, because the rule is the thing that gets reimplemented
 * slightly differently in three places and then disagrees: a node applying a write, a gateway
 * rendering an answer, and a console printing one all have to scope rows by the marker that preceded
 * them, and all three are a `while (kvr_next)` loop that is three lines away from being right.
 *
 * The marker is CONSUMED here -- walk_next() returns rows only -- and the current scope is read off
 * the walker. So a caller cannot forget to handle the marker, and cannot handle it as if it were a
 * row of the form it introduces.
 *
 * AN UNREADABLE MARKER STOPS THE WALK. That is the one place where this protocol's usual "skip what
 * you do not understand" is the wrong answer, and it is worth being exact about why: skipping an
 * unknown ROW loses that row, which is the cost of forward compatibility and is paid knowingly.
 * Skipping an unreadable MARKER does not lose anything -- it MISDIRECTS everything after it, onto
 * whichever form was in scope before. A corrupt byte that should have cost one row would instead
 * write another form's rows with this one's values. So the walk ends and says so, and the caller
 * refuses the record rather than applying the part it thinks it understood.
 * ------------------------------------------------------------------------- */

typedef struct {
    const uint8_t *buf;
    size_t len, cur;
    uint8_t class_;
    uint8_t form; /* FORM_CLASS until the record declares one                                 */
    bool bad;     /* the walk stopped on an unreadable form marker, not at the end            */
} iotdata_node_settings_walk_t;

static inline void iotdata_node_settings_walk_init(iotdata_node_settings_walk_t *const w, const uint8_t class_, const uint8_t *const buf, const size_t len) {
    *w = (iotdata_node_settings_walk_t){ .buf = buf, .len = len, .cur = 0u, .class_ = class_, .form = IOTDATA_NODE_SETTINGS_FORM_CLASS, .bad = false };
}

static inline bool iotdata_node_settings_walk_next(iotdata_node_settings_walk_t *const w, uint8_t *const row, const uint8_t **const val, uint8_t *const vlen) {
    uint8_t k = 0, n = 0;
    const uint8_t *v = NULL;
    while (!w->bad && iotdata_kvr_next(w->buf, w->len, &w->cur, &k, &v, &n)) {
        if (k == IOTDATA_NODE_SETTINGS_FORM) {
            if (n != 1u) {
                w->bad = true; /* see above: this is misdirection, not loss */
                return false;
            }
            w->form = v[0];
            continue;
        }
        if (row)
            *row = k;
        if (val)
            *val = v;
        if (vlen)
            *vlen = n;
        return true;
    }
    return false;
}

/* -------------------------------------------------------------------------
 * DIAGNOSTICS keys (0x06)
 *
 * BOTH WAYS SINCE 2026-12-21 (I.88), as CONTROL is. FROM a node it carries the records; TO a node
 * it carries the recorder's own controls, which were REQUEST's subject RECORDER (0x42) until then.
 * Matt's reason: diagnostics are a narrow special case, and a node that keeps none should be able
 * to leave them out altogether without leaving holes in REQUEST, CONTROL, CONFIG or SETTINGS -- and
 * a recorder of another shape should be able to bring keys of its own.
 *
 * THE HIGH NIBBLE SAYS WHAT KIND OF KEY IT IS, with room left in each:
 *
 *   0x0*  DATA     what the recorder holds: the system it is, and its records
 *   0x1*  CONTROL  a verb done to the recorder, sent to a node
 *   0x2*  CONFIG   a setting of the recorder
 *
 * TYPE IS A FACT ABOUT THE NODE, AND ASKED FOR AS ANY OTHER IS (stage 4g, 2026-12-22). It says which system
 * the node keeps, and so what its DATA holds, and it never changes: so it goes where it is asked for --
 * named, or among an empty selection's default keys -- and not on every answer (Matt: "TYPE can be
 * obtained and then it is known to be a fixed property of the node. we don't need to waste bandwidth to
 * send it all the time when it is always invariant"). Nor does a control carry one: a key sent to a node
 * is its own recorder's, and a TYPE sent to one is a DATA key sent down, counted unknown as any is.
 * Until stage 4g TYPE led every answer and every control, and a key with no TYPE ahead of it was
 * unknown -- a safeguard dropped on purpose ("this does lower a bit of safeguard, but this is
 * diagnostics and i think it's appropriate"). DATA carries the records themselves -- as many per
 * packet as the node chooses, split across packets however suits it. SYNC is what places the records
 * in it, where the node knows the real time, and NEXT says how far they have got: each goes where it
 * is asked for (stage 4e).
 *
 * A CONTROL IS COUNTED AS ANY COMMAND IS: `commands`, `refused` or `unknown` in STATUS, by the one
 * walk every node layer shares (iotdata_node_diagnostics_walk_*, in the platform's iotdata_node_control.h).
 * So is a SETTING written to a node, which is what a refusal names when a value is out of range.
 * A NODE THAT KEEPS NO RECORDER counts every control and setting unknown, a FETCH among them, and
 * answers a REQUEST empty (stage 4g; it counted the whole TLV unreceivable until then). Matt's line:
 * "REQUEST is kind of a discovery, so an empty response says there's nothing there. but trying to use
 * the functionality if it doesn't exist is an error".
 *
 * A SETTING TRAVELS BOTH WAYS: written TO a node by a DIAGNOSTICS that carries it, and read FROM one
 * by a REQUEST that names it, or by an empty one.
 *
 * AN EMPTY SELECTION IS THE DEFAULT KEYS, AND THE RECORDS ARE NOT AMONG THEM (I.88, stage 4b). Asked
 * for nothing in particular, a node says what its recorder IS: its TYPE, its clock (SYNC, 0 where it
 * does not know the real time), its state (STATE, HELD, OLDEST, NEXT, MARK) and its settings -- enough to decide what
 * to ask for next, and to place what comes. The records come only where DATA is named: a REQUEST naming it gets the newest DATA_DEFAULT of them, a schedule's rule
 * naming it what is new since the last such report, and a FETCH whatever window it says. The whole
 * store is a FETCH from 0 of many 0. On a node that keeps four thousand records it is hours on the air, and an
 * empty question is not where anybody means that. iotdata_node_diagnostics_names_data() is the test.
 * ----------------------------------------------------------------------- */

/* THE KEYS AS MATT'S TABLE NUMBERS THEM (I.88, stage 4f, 2026-12-21): a wire change, made together with stage 4e's and
   before either ran, so nothing outside the lab ever spoke the numbers before it. */
#define IOTDATA_NODE_DIAGNOSTICS_TYPE         0x00 /* u8, IOTDATA_NODE_DIAGNOSTICS_TYPE_* -- the system, and what DATA holds */
#define IOTDATA_NODE_DIAGNOSTICS_DATA         0x01 /* bytes: the records (blackbox CSV lines), from a node   */
#define IOTDATA_NODE_DIAGNOSTICS_STATE        0x02 /* u8, IOTDATA_NODE_DIAGNOSTICS_STATE_*: whether it records, from a node */
#define IOTDATA_NODE_DIAGNOSTICS_SYNC         0x03 /* u64: the real time at uptime 0, 0 if unknown: below   */
#define IOTDATA_NODE_DIAGNOSTICS_HELD         0x04 /* u32: how many records it holds, from a node          */
#define IOTDATA_NODE_DIAGNOSTICS_OLDEST       0x05 /* u32: the number of the oldest it holds; 0 for none   */
#define IOTDATA_NODE_DIAGNOSTICS_NEXT         0x06 /* u32: the number its next record will carry           */
#define IOTDATA_NODE_DIAGNOSTICS_MARK         0x07 /* u32: the number its next scheduled report begins at  */

#define IOTDATA_NODE_DIAGNOSTICS_ENABLE       0x10 /* u8: 0 stops recording, 1 starts it -- for this boot   */
#define IOTDATA_NODE_DIAGNOSTICS_TRACE        0x11 /* u16 seconds: the frame trace, to the node's own console; 0 stops it: see below */
#define IOTDATA_NODE_DIAGNOSTICS_FETCH        0x12 /* [from i32[, many u16]]: records, answered on the air: see below */
#define IOTDATA_NODE_DIAGNOSTICS_DUMP         0x13 /* [from i32[, many u16]]: records, to the node's own console: see below */
#define IOTDATA_NODE_DIAGNOSTICS_CLEAR        0x14 /* [until u32]: up to and including that number; empty, all of them: see below */
#define IOTDATA_NODE_DIAGNOSTICS_INJECT       0x15 /* u8 byte count, 1..255: raw bytes STRAIGHT AT THE RADIO */

/* THE RECORDER'S SETTINGS (I.88, stage 1b, 2026-12-21). They were CONFIG rows 0x48..0x4B, which only
   the reference gateway had and read once, at its start. Every node with a recorder has them now:
   applied when written, and kept across a restart -- in the node's state, or on a host in the
   configuration it already writes. MAX_SECONDS is a setting where the recorder is written down by
   time, which is every node's since 2026-12-22 (I.88 (7)); a build that writes its own down, and
   none does now, has no such number, so it neither reports the key nor takes it.
   DATA_DEFAULT (stage 3b as REPORT_MAX; stage 4f, Matt's design) is how many records go where nobody
   said how many: a REQUEST naming DATA gets the newest so many, a FETCH or a DUMP without a `many` so
   many, and a scheduled report so many at most from where the last left off. A `many` that is said is
   what is sent, and a `many` of 0 is every record. The setting itself takes no 0, which would make
   saying nothing mean a node's whole store. */
#define IOTDATA_NODE_DIAGNOSTICS_ENABLED      0x20 /* u8: 0 or 1 -- whether it records, now and from every start */
#define IOTDATA_NODE_DIAGNOSTICS_MAX_SECONDS  0x21 /* u32: how long a record may wait to be written down; 0 = at once */
#define IOTDATA_NODE_DIAGNOSTICS_MAX_RECORDS  0x22 /* u32: records kept before the oldest goes; 0 = no limit */
#define IOTDATA_NODE_DIAGNOSTICS_MAX_BYTES    0x23 /* u32: bytes kept, every record together, on every store (a host: its files together); 0 = no limit */
#define IOTDATA_NODE_DIAGNOSTICS_DATA_DEFAULT 0x24 /* u16: records sent where no count is given, 1..65535: see above */
#define IOTDATA_NODE_DIAGNOSTICS_DETAIL       0x25 /* u16: what is recorded beyond the default, a bit each: see below the kinds */
#define IOTDATA_NODE_DIAGNOSTICS_FILTER       0x26 /* string, 0..48: which records are kept, by their tags; empty, all: see below the kinds */

/* THE KIND OF A KEY, which is its high nibble -- asked as a question so that no reader repeats the
   mask, and so that a key added at 0x16 or 0x26 is the right kind without anybody saying so. */
#define IOTDATA_NODE_DIAGNOSTICS_KIND_DATA    0x00
#define IOTDATA_NODE_DIAGNOSTICS_KIND_CONTROL 0x10
#define IOTDATA_NODE_DIAGNOSTICS_KIND_CONFIG  0x20

static inline uint8_t iotdata_node_diagnostics_key_kind(const uint8_t key) {
    return (uint8_t)(key & 0xF0u);
}

/* DETAIL: WHAT THE RECORDER RECORDS BEYOND ITS DEFAULT (2026-12-21, Matt's design), a bit each, so that more
   can be had where more is needed without every node recording everything all the time. A frame carries
   flags of its own on its way to the radio (IOTDATA_NODE_FRAME_FLAG_*, in the platform's recorder): a module
   may have one recorded whatever this says, and DIAGNOSTICS has its own answers NOT recorded -- "there's no
   need to make a debug output about the debug output" -- unless PAGES asks for exactly that.
     FRAMES_TX  every frame the node sends is recorded (FTX), a relay's forwards among them, and not only those
                a module flags.
     PAGES      every page of an answer is recorded, any subject's -- its BUILD and its TRANSMIT -- and its frame.
                By default an answer leaves one record, the one of its asking: the REQUEST, the console's command,
                the FETCH, or the rule that fired. A page that fails is recorded whatever this says.
     FRAMES_RX  every frame the node hears is recorded (FRX).
   THE FRAMES ARE THE RADIO'S, every one whatever is in it: a relay forwards what it does not look inside, so a
   module's frames of its own are the module's to record. Both are on by default in a development build and off in
   a release one. Until I.90 (2026-12-22) FRAMES was 0x0001 and the frames sent alone, frames heard being recorded
   whatever it said; it is the frames sent still, so a DETAIL kept with it means what it did of those. */
#define IOTDATA_NODE_DIAGNOSTICS_DETAIL_FRAMES_TX 0x0001u
#define IOTDATA_NODE_DIAGNOSTICS_DETAIL_PAGES     0x0002u
#define IOTDATA_NODE_DIAGNOSTICS_DETAIL_FRAMES_RX 0x0004u
#define IOTDATA_NODE_DIAGNOSTICS_DETAIL_ALL       0x0007u /* every bit defined: a value with any other is refused */

/* FILTER: WHICH RECORDS ARE KEPT, BY THEIR TAGS (2026-12-22, Matt's design). APPLIED AS EACH RECORD IS WRITTEN, never
   as one is read, and a clear's own record whatever it says: a node keeps it as it keeps its other settings, answers
   with it, and NODE/RESET defaults it. DETAIL is its sibling -- what is recorded beyond the default -- and this is what
   of it is kept. One sign for the whole list, so that it is one rule and not an order of them:
     (empty)    every record, the default
     +FTX,FRX   only these tags
     -ND,LC     every tag but these
   A tag is 1..8 of A-Z, 0-9 and _, as the recorder's own tags are, and there are at most 16 of them, none empty; the
   whole is at most 48 characters, so that it fits beside the rest of a first page. A list with no sign is refused, as
   is anything else that is not this, with the reason. A string on the air, with no terminator: its length is its own. */
#define IOTDATA_NODE_DIAGNOSTICS_FILTER_MAX       48u
#define IOTDATA_NODE_DIAGNOSTICS_FILTER_TAG_MAX   8u
#define IOTDATA_NODE_DIAGNOSTICS_FILTER_TAGS_MAX  16u

/* NULL WHERE IT IS ONE, OR WHY IT IS NOT. `len` characters, with no terminator owed: as it comes off the air. Here and
   not in the recorder, so that every door that takes one -- the air, a console, a host's configuration -- asks the same
   question. */
static inline const char *iotdata_node_diagnostics_filter_check(const char *const text, const size_t len) {
    if (len == 0u)
        return NULL;
    if (len > IOTDATA_NODE_DIAGNOSTICS_FILTER_MAX)
        return "filter is at most 48 characters";
    if (text[0] != '+' && text[0] != '-')
        return "filter begins with + (only these tags) or - (every tag but these)";
    size_t tags = 0u, run = 0u;
    for (size_t i = 1u; i <= len; i++) {
        if (i == len || text[i] == ',') {
            if (run == 0u)
                return "a filter's tags are not empty: +TAG,TAG or -TAG,TAG";
            if (++tags > IOTDATA_NODE_DIAGNOSTICS_FILTER_TAGS_MAX)
                return "a filter has at most 16 tags";
            run = 0u;
        } else if ((text[i] >= 'A' && text[i] <= 'Z') || (text[i] >= '0' && text[i] <= '9') || text[i] == '_') {
            if (++run > IOTDATA_NODE_DIAGNOSTICS_FILTER_TAG_MAX)
                return "a filter's tag is 1..8 characters";
        } else
            return "a filter's tags are A-Z, 0-9 and _, with one sign for the whole list";
    }
    return NULL;
}

/* WHAT `DATA` HOLDS. The name is the KEY's, with the member appended, so the family and the field
   that carries it cannot drift apart -- and so that a `grep IOTDATA_NODE_DIAGNOSTICS_TYPE` returns
   the key and every value it can take, which is the question a reader of the wire actually has.
   WAS `IOTDATA_NODE_DIAG_BLACKBOX` until 2026-12-08 (I.16). That prefix is also the platform's five
   INSTRUMENTATION macros -- IOTDATA_NODE_DIAG, _DIAG_SCHEDULE, _DIAG_CONSOLE, _DIAG_SETTINGS,
   _DIAG_TEXT, in iotdata_node_diagnostics_node.h -- which are ours and function-like, where these
   are the library's and are values. Nothing was ambiguous while this family had ONE member; the
   cost was to a reader and to a sweep, and it was going to be paid by whoever added the second
   value from the wire spec and found it landing in the middle of five unrelated macros. Renamed
   BEFORE that commit rather than during it. */
#define IOTDATA_NODE_DIAGNOSTICS_TYPE_BLACKBOX     0x00 /* blackbox records, CSV as stored          */

/* WHAT `STATE` SAYS (I.88, stage 4b): whether the recorder can be read, and whether it is adding to what it
   holds. NOT_STARTED is a recorder that did not start this boot -- off from the node's start, or one that
   failed to -- which holds nothing it can read (NEVER until stage 4f; the value is the same). STOPPED was started and then stopped by ENABLE 0: what it holds
   can still be read, and nothing is added to it. With HELD, OLDEST and NEXT beside it, a reader has the
   whole range it may FETCH: OLDEST up to NEXT less one.
   A RECORDER THAT NEVER OPENED TAKES CLEAR AND DUMP ALL THE SAME (stage 4c): there is nothing to clear and
   nothing to dump, and saying so is the answer -- where it was UNKNOWN, which says there is no such key. */
#define IOTDATA_NODE_DIAGNOSTICS_STATE_NOT_STARTED 0x00
#define IOTDATA_NODE_DIAGNOSTICS_STATE_RECORDING   0x01
#define IOTDATA_NODE_DIAGNOSTICS_STATE_STOPPED     0x02

/* SYNC: THE REAL TIME AT WHICH THE RECORDER'S CLOCK READ 0 (I.88, stage 2c; stage 4e, 2026-12-21, Matt's
 * design). Every class stamps a record `seq:up_ms` -- its number, and the node's uptime since it was last
 * POWERED ON (I.86(h)) -- so a record says WHICH and WHEN-SINCE-POWER-ON, and nothing at all about the
 * real time, which most nodes never know. SYNC is the one number that turns the second into the real time:
 *
 *     [0..7]  epoch_ms  u64  the real time, ms since 1970 UTC, at which the uptime was 0
 *
 * SO A RECORD OF THIS POWER-ON stamped `up` was written at epoch_ms + up. A node works it out as it is
 * asked, from its clock and its uptime read together -- backwards, so the records it wrote before it knew
 * the time are placed as well -- and A NODE THAT HAS NEVER KNOWN THE REAL TIME SAYS SO, WITH A SYNC OF 0
 * (stage 4g; it sent none at all until then, and Matt: "asking for sync and not getting it could be implied
 * as it is missing, lost or so on -- using all 0s or all 1s says something: i don't have it"). Its
 * records are read on their uptime alone, which is enough for a diagnostic. A record from before this
 * power-on (the uptime falls back where a power-on was) is not placed by this SYNC, only ordered by its
 * number.
 * NOT ON EVERY ANSWER (stage 4e): SYNC goes where it is asked for, as NEXT does -- among an empty
 * selection's default keys, and on a rule's report where its scope names it -- and not ahead of every
 * page of records, which a reader that asked once does not need told again. Ask, and use it thereafter.
 * BIG-ENDIAN AND POSITIONAL, as a manifest is: a value longer than this is read for what is here and
 * its tail ignored, so a field added later goes at the end. */
#define IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE         8u
typedef struct {
    uint64_t epoch_ms; /* the real time at uptime 0; 0: the node does not know the real time, and says so */
} iotdata_node_diagnostics_sync_t;

/* Returns the length written, or 0 if it does not fit. A SYNC OF 0 IS WRITTEN as any other is, eight bytes of it, because
   it is the node saying it does not know the real time (stage 4g) -- until then it wrote nothing, and a reader that asked
   could not tell "not known" from "lost". Never cut short, since a clock with half its bytes is a different clock. */
static inline size_t iotdata_node_diagnostics_sync_encode(uint8_t *const buf, const size_t size, const iotdata_node_diagnostics_sync_t *const s) {
    if (!buf || !s || size < (size_t)IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE)
        return 0;
    iotdata_node_entry_put_u64(buf, 0, s->epoch_ms);
    return (size_t)IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE;
}

/* Read one back: false for a value too short to be one. Anything past eight bytes is a later field this
   reader does not know. */
static inline bool iotdata_node_diagnostics_sync_decode(const uint8_t *const val, const size_t vlen, iotdata_node_diagnostics_sync_t *const out) {
    if (!val || !out || vlen < (size_t)IOTDATA_NODE_DIAGNOSTICS_SYNC_SIZE)
        return false;
    out->epoch_ms = iotdata_node_entry_get_u64(val, 0);
    return true;
}

/* FETCH AND DUMP: A SPAN OF RECORDS, BY NUMBER (I.88, stages 3a and 4c; I.82(a); stage 4f, 2026-12-21, Matt's design).
 * FETCH is answered on the air, as a REQUEST is -- the records, oldest first -- and DUMP prints them on
 * the node's own console. Both say which records in the same words, each of them optional, and a word left out takes
 * a default -- "they can specify all two, one or no arguments, and in each case, anything missing uses a default":
 *
 *     (empty)                                   from the MARK, DATA_DEFAULT of them: what is new since the last scheduled report
 *     [0..3]  from  i32                         from that number on, DATA_DEFAULT of them
 *     [0..3]  from  i32, [4..5]  many  u16      from that number on, `many` of them; 0 for every one there is
 *
 *     from  0 and up: the record numbered so, and those after it (0 and 1: the oldest held)
 *           below 0: that many numbers before the next, so -20 is the last twenty
 *
 * SO "THE LAST TWENTY" IS from -20 many 20, and "from n, ten at a time" is from n many 10: a reader that has everything
 * up to n asks from n+1 next, and paces itself by `many`. That is the high-water mark, in a reader's hands (Matt,
 * 2026-12-21). EVERYTHING IS from 0 many 0, which has to be said: from a node that keeps thousands of records it is
 * hours on the air, and never what saying nothing means.
 * SAYING NOTHING IS "WHAT IS NEW SINCE THE LAST SCHEDULED REPORT" (Matt, 2026-12-21: "the case of FETCH with no from, should
 * use MARK" -- "so a periodically reporting sensor could be asked an empty FETCH which will just return X many records since
 * the last periodic report. then the next periodic report will continue"). It begins at the MARK and takes DATA_DEFAULT: the
 * window the next scheduled report would send, or -- with the mark lost, as a cold start's is -- the newest DATA_DEFAULT, as
 * that report's is then. AND IT MOVES THE MARK, as that report's pages would (Matt, the same day: "a FETCH should advance the
 * MARK. a periodic report could also be lost as well. there's nothing special about periodic vs. FETCH. if the recipient
 * detects a missing sequence, it can re-request"): so the next report, or the next FETCH that says nothing, continues after
 * it, and saying nothing again and again walks the series DATA_DEFAULT at a time. A FETCH that gives a `from` is the
 * re-request, and moves nothing; nor does a DUMP, whatever it says -- "it is more like debug logging".
 * A NUMBER AND NOT A PLACE IN THE STORE, so that the question means the same whatever a node has thrown out in between;
 * a negative one is counted back from NEXT, which a reader that wants to see what it was counted from asks for (stage
 * 4e). A number a node skipped (a record it could not write) is simply not there, so the last twenty can be nineteen.
 * An absolute `from` reaches 2^31 - 1, which at sixteen records a minute is some 255 years.
 * BIG-ENDIAN AND POSITIONAL, as SYNC is: a value is read for what is there, so five bytes are a `from` and a byte this
 * reader does not know, and a narrower question (a tag, a time) can go after `many`. One to three bytes are no `from`,
 * and refused. */
#define IOTDATA_NODE_DIAGNOSTICS_SPAN_SIZE 6u /* a `from` and a `many`: the most a span says */
typedef struct {
    uint8_t parts; /* how many were given: 0 none, 1 from alone, 2 from and many */
    int32_t from;
    uint16_t many; /* 0: every record there is */
} iotdata_node_diagnostics_span_t;

/* Returns the length written, 0, 4 or 6 as `parts` says: so 0 is the empty value, and 0 too where it does not fit --
   a caller that gave a `from` checks for more. */
static inline size_t iotdata_node_diagnostics_span_encode(uint8_t *const buf, const size_t size, const iotdata_node_diagnostics_span_t *const s) {
    if (!buf || !s || s->parts == 0u)
        return 0;
    const size_t len = (s->parts >= 2u) ? (size_t)IOTDATA_NODE_DIAGNOSTICS_SPAN_SIZE : 4u;
    if (size < len)
        return 0;
    iotdata_node_entry_put_u32(buf, 0, (uint32_t)s->from); /* two's complement on the wire, and a conversion C defines */
    if (s->parts >= 2u)
        iotdata_node_entry_put_u16(buf, 4, s->many);
    return len;
}

/* Read one back: false only for a value that is not empty and too short for a `from`. The sign comes back without a
   conversion C leaves to the compiler: a word with its top bit set is the negative whose complement it is. */
static inline bool iotdata_node_diagnostics_span_decode(const uint8_t *const val, const size_t vlen, iotdata_node_diagnostics_span_t *const out) {
    if (!out || (vlen > 0u && (!val || vlen < 4u)))
        return false;
    *out = (iotdata_node_diagnostics_span_t){ .parts = (vlen == 0u) ? 0u : (vlen < (size_t)IOTDATA_NODE_DIAGNOSTICS_SPAN_SIZE) ? 1u : 2u };
    if (out->parts > 0u) {
        const uint32_t u = iotdata_node_entry_get_u32(val, 0);
        out->from = (u & 0x80000000u) ? -(int32_t)(~u) - 1 : (int32_t)u;
    }
    if (out->parts > 1u)
        out->many = iotdata_node_entry_get_u16(val, 4);
    return true;
}

/* THE NUMBER A SPAN STARTS AT, given the number the node's next record will carry, its MARK and its DATA_DEFAULT. No `from`
   is the MARK (stage 4f) -- or, where the mark is lost (0, or past the next number, which nothing should make), the newest
   DATA_DEFAULT, counted back as -DATA_DEFAULT would be, as a scheduled report's is. A `from` further back than there are
   numbers starts at the oldest, and INT32_MIN is counted without overflowing. */
static inline uint32_t iotdata_node_diagnostics_span_start(const iotdata_node_diagnostics_span_t *const s, const uint32_t next, const uint32_t mark, const uint16_t data_default) {
    if (s->parts == 0u && mark != 0u && mark <= next)
        return mark;
    const int32_t from = (s->parts == 0u) ? -(int32_t)data_default : s->from;
    if (from >= 0)
        return (uint32_t)from;
    const uint32_t back = (uint32_t)(-(from + 1)) + 1u;
    return next > back ? next - back : 0u;
}

/* AND HOW MANY IT TAKES AT MOST: DATA_DEFAULT where it says no `many`, and every record there is -- UINT32_MAX -- for a
   `many` of 0. */
static inline uint32_t iotdata_node_diagnostics_span_many(const iotdata_node_diagnostics_span_t *const s, const uint16_t data_default) {
    if (s->parts < 2u)
        return data_default;
    return (s->many == 0u) ? UINT32_MAX : (uint32_t)s->many;
}

/* CLEAR: EVERY RECORD UP TO AND INCLUDING A NUMBER, OR ALL OF THEM (I.88, stage 4c). Its value, which was a
 * stamp nothing read:
 *
 *     (empty)         every record the node holds
 *     [0..3]  until  u32  every record numbered `until` or less, and none after it
 *
 * SO A READER THAT HOLDS EVERYTHING UP TO Y CLEARS UNTIL Y, and the node keeps only what it has not been
 * read for -- the other half of the high-water mark a FETCH from Y+1 is. An `until` at or past the newest
 * is all of them, and 0 is none, since no record carries 0. What is cleared is gone to every reader; a
 * store that cannot unwrite part of itself -- a flash log is erased a sector at a time -- holds it until its
 * oldest are thrown out in the ordinary way, and the count a node states is of what can still be read.
 * Positional, as FETCH's is: a longer value is read for its first four bytes. */
#define IOTDATA_NODE_DIAGNOSTICS_CLEAR_SIZE 4u
typedef struct {
    bool all;       /* the value was empty: every record */
    uint32_t until; /* or those numbered this or less */
} iotdata_node_diagnostics_clear_t;

/* Returns the length written: 0 for every record, which is the empty value, and 0 too where it does not fit
   -- so a caller asking for a number checks for four. */
static inline size_t iotdata_node_diagnostics_clear_encode(uint8_t *const buf, const size_t size, const iotdata_node_diagnostics_clear_t *const c) {
    if (!buf || !c || c->all || size < (size_t)IOTDATA_NODE_DIAGNOSTICS_CLEAR_SIZE)
        return 0;
    iotdata_node_entry_put_u32(buf, 0, c->until);
    return (size_t)IOTDATA_NODE_DIAGNOSTICS_CLEAR_SIZE;
}

/* False for a value that is neither empty nor long enough to be a number. */
static inline bool iotdata_node_diagnostics_clear_decode(const uint8_t *const val, const size_t vlen, iotdata_node_diagnostics_clear_t *const out) {
    if (!out || (vlen > 0u && (!val || vlen < (size_t)IOTDATA_NODE_DIAGNOSTICS_CLEAR_SIZE)))
        return false;
    out->all = (vlen == 0u);
    out->until = out->all ? 0u : iotdata_node_entry_get_u32(val, 0);
    return true;
}

/* DUMP: THE RECORDS TO THE NODE'S OWN CONSOLE (I.88, stage 4c), and on the air nothing but the node's `ok`. It takes
 * the span FETCH takes, read the same way (stage 4f): nothing is from the MARK, as a FETCH's nothing is, and
 * the whole store is from 0 many 0. But it never MOVES the mark, where a FETCH that says nothing does (Matt:
 * "DUMP should be different though, since it is more like debug logging, so it shouldn't advance MARK"). Until stage 4f a DUMP of nothing was the whole store and a `from` alone ran to the
 * newest; consistency with FETCH is worth more than the shorter way of saying "all of it" at a console. */

/* TRACE: THE DECODED FRAME TRACE, FOR SO MANY SECONDS (I.88, stage 4d; I.63). One line per frame the node
 * sends or hears, to its OWN console -- what a packet capture gives, taken apart by the library's own
 * decoders. It was a console's switch only, and a sensor had no door to it at all: a build knob
 * (TRACE_FROM_BOOT) stood in, which traced from boot and could not be stopped.
 *
 *     [0..1]  seconds  u16   how long from now, 1..65535 (some eighteen hours); 0 stops it
 *
 * ALWAYS FOR A TIME over the air, never "on": a trace is verbose enough to matter on a slow console, and one
 * left running by a message that was lost would run until somebody reached the node. A console may still
 * say `on`, where the person who said it is there to say `off`. Applied at once, and kept in RAM only: a
 * restart ends it, as it ends every other diagnostic a run might leave behind. */

/* THE NUMBER A RECORD CARRIES: the digits between its tag's comma and its stamp's colon, as in
   `ND,1695:8052633,6,4,...`. False for one that carries none -- a store holds what it held, and the
   reference gateway's stamps before 2026-12-21 were wall-clock milliseconds with no number. Over
   `len` bytes and not to a NUL, because a DATA value is not a string. A node reads it to know how far
   its scheduled reports have got (stage 3b), and a reader to know which records it holds. */
static inline bool iotdata_node_diagnostics_record_number(const char *const rec, const size_t len, uint32_t *const number) {
    if (!rec || !number)
        return false;
    size_t i = 0;
    while (i < len && rec[i] != ',')
        i++;
    if (++i >= len || rec[i] < '0' || rec[i] > '9')
        return false;
    uint64_t v = 0;
    for (; i < len && rec[i] >= '0' && rec[i] <= '9'; i++)
        if ((v = v * 10u + (uint64_t)(rec[i] - '0')) > UINT32_MAX)
            return false;
    if (i >= len || rec[i] != ':')
        return false;
    *number = (uint32_t)v;
    return true;
}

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
#define IOTDATA_NODE_WIDTH_VARIABLE 0

typedef struct {
    uint8_t key;
    uint8_t width;
    const char *name;
} iotdata_node_keydef_t;

/* ONE ROW, FOR AN APPLICATION-CONTRIBUTED KEY LIST. The X-macro the application writes takes this
   as its argument, exactly as a config ENTRIES list takes its own row macro. */
#define IOTDATA_NODE_KEYDEF_ROW(k, w, n)                { (k), (w), (n) },
#define IOTDATA_NODE_KEYDEF_ASSERT_PROPRIETARY(k, w, n) _Static_assert((k) >= 0x80, "a PROPRIETARY status key must have its high bit set (0x80..0xFF): " n);

/* Nothing, unless the application says otherwise before including this header. */
#ifndef IOTDATA_NODE_STATUS_KEYS_PROPRIETARY
#define IOTDATA_NODE_STATUS_KEYS_PROPRIETARY(X)
#endif

static const iotdata_node_keydef_t iotdata_node_tlv_keys_receive[] = {
    { IOTDATA_NODE_RECEIVE_DURATION_S, 2, "duration-s" },
    { IOTDATA_NODE_RECEIVE_TYPES, 2, "types" },
    { IOTDATA_NODE_RECEIVE_KINDS, 2, "kinds" },
    { IOTDATA_NODE_RECEIVE_DELAY_S, 4, "delay-s" },
};

static const iotdata_node_keydef_t iotdata_node_tlv_keys_version[] = {
    { IOTDATA_NODE_VERSION_HARDWARE, IOTDATA_NODE_WIDTH_VARIABLE, "hardware" }, { IOTDATA_NODE_VERSION_FIRMWARE, IOTDATA_NODE_WIDTH_VARIABLE, "firmware" },         { IOTDATA_NODE_VERSION_SOFTWARE, IOTDATA_NODE_WIDTH_VARIABLE, "software" },
    { IOTDATA_NODE_VERSION_SERIAL, IOTDATA_NODE_WIDTH_VARIABLE, "serial" },     { IOTDATA_NODE_VERSION_CAPABILITIES, IOTDATA_NODE_WIDTH_VARIABLE, "capabilities" }, { IOTDATA_NODE_VERSION_IMAGE, IOTDATA_NODE_VERSION_IMAGE_BYTES, "image" },
};

/* THREE ROWS FOR FORTY-FIVE KEYS, because a VARIANT key is [flavour:3][variant:4] and only the
   FLAVOUR has a name -- the index is a number, which a renderer prints rather than looks up. So
   the lookup canonicalises a key to its flavour first (__iotdata_node_tlv_key_canon), exactly as
   REQUEST's and CONTROL's "table" is the subject list.
 *
 * EACH ROW'S KEY IS THE WILDCARD FORM, index 15, AND THAT IS THE POINT. The table is also the
   vocabulary a WORD resolves through (see A SELECTION IS A LIST OF KEYS), so `vari labels` turns
   into whatever is in this column -- and the useful meaning of a bare flavour word is "every
   variant's labels", not "variant 0's". Keying the rows at the flavour BASE would have made the
   two directions disagree silently: the word would have resolved to 0x10 and quietly asked about
   one variant, which is a wrong answer rather than an error. So a row's key is flavour|ALL, and
   canonicalising any key to flavour|ALL is the same operation as asking what flavour it is.
 *
 * The three names are the three JSON members the gateway already renders, which is not a
   coincidence: the flavours were chosen to be the things a reader wants separately. `fields` also
   retires the one word this vocabulary had that did not read like its meaning -- the ENTRY key was
   spelt `variant`, so `vari variant` was the odd phrase the control suite complained about. */
static const iotdata_node_keydef_t iotdata_node_tlv_keys_variant[] = {
    { IOTDATA_NODE_VARIANT_KEY(IOTDATA_NODE_VARIANT_IDS, IOTDATA_NODE_VARIANT_INDEX_ALL), IOTDATA_NODE_WIDTH_VARIABLE, "fields" },
    { IOTDATA_NODE_VARIANT_KEY(IOTDATA_NODE_VARIANT_LABELS, IOTDATA_NODE_VARIANT_INDEX_ALL), IOTDATA_NODE_WIDTH_VARIABLE, "labels" },
    { IOTDATA_NODE_VARIANT_KEY(IOTDATA_NODE_VARIANT_NAME, IOTDATA_NODE_VARIANT_INDEX_ALL), IOTDATA_NODE_WIDTH_VARIABLE, "name" },
};

static const iotdata_node_keydef_t iotdata_node_tlv_keys_status[] = { { IOTDATA_NODE_STATUS_UPTIME_S, 4, "uptime_secs" },
                                                                      { IOTDATA_NODE_STATUS_LIFETIME_S, 4, "lifetime_secs" },
                                                                      { IOTDATA_NODE_STATUS_RESTARTS, 2, "restarts" },
                                                                      { IOTDATA_NODE_STATUS_REASON, 1, "reason" },
                                                                      { IOTDATA_NODE_STATUS_TEMPERATURE_C, 1, "temperature_c" },
                                                                      { IOTDATA_NODE_STATUS_SUPPLY_MV, 2, "supply_mv" },
                                                                      { IOTDATA_NODE_STATUS_HEAP_FREE_BYTES, 4, "heap_free_bytes" },
                                                                      { IOTDATA_NODE_STATUS_HEAP_MIN_BYTES, 4, "heap_min_bytes" },
                                                                      { IOTDATA_NODE_STATUS_ACTIVE_S, 4, "active_secs" },
                                                                      { IOTDATA_NODE_STATUS_NODE_PEERS_COUNT, 1, "stations_count" },
                                                                      { IOTDATA_NODE_STATUS_NODE_PEERS_ENTRY, IOTDATA_NODE_STATUS_NODE_PEERS_ENTRY_SIZE, "station" },
                                                                      { IOTDATA_NODE_STATUS_FILTERS_COUNT, 1, "filters_count" },
                                                                      { IOTDATA_NODE_STATUS_FILTERS_ENTRY, IOTDATA_NODE_STATUS_FILTERS_ENTRY_SIZE, "filter" },
                                                                      /* the content VOLUME (§15), where a per-object table used to be */
                                                                      { IOTDATA_NODE_STATUS_CONTENT_OBJECTS, 1, "content_objects" },
                                                                      { IOTDATA_NODE_STATUS_CONTENT_COMPLETE, 1, "content_complete" },
                                                                      { IOTDATA_NODE_STATUS_CONTENT_MANIFESTS, 1, "content_manifests" },
                                                                      { IOTDATA_NODE_STATUS_CONTENT_BYTES_HELD, 4, "content_bytes_held" },
                                                                      { IOTDATA_NODE_STATUS_CONTENT_CHUNKS_HELD, 4, "content_chunks_held" },
                                                                      { IOTDATA_NODE_STATUS_CONTENT_CHUNKS_WANTED, 4, "content_chunks_wanted" },
                                                                      { IOTDATA_NODE_STATUS_CONTENT_IDLE_AVG_S, 4, "content_idle_avg_secs" },
                                                                      { IOTDATA_NODE_STATUS_CONTENT_SPACE_FREE_BYTES, 4, "content_space_free_bytes" },
                                                                      { IOTDATA_NODE_STATUS_CONTENT_PERSISTENT, 1, "content_persistent" },
                                                                      { IOTDATA_NODE_STATUS_IMAGE, 1, "image" },
                                                                      /* ADDED WITH THE KEY AND NOT AFTER IT. This row was missed when PERSIST was defined, and the
                                                                         key then existed on the wire with no name: the relay's own suite caught it the moment a
                                                                         builder actually emitted one ("every key is a known one"), and until then no reader could
                                                                         have named it either. A key without a keydef is a key nothing can render. */
                                                                      { IOTDATA_NODE_STATUS_PERSIST, 1, "persist" },
                                                                      /* ... and this row was written in the same commit as its key, because of the sentence above.
                                                                         UNSIGNED, so it is not the trap the signed keys are: an i8 key whose group's decode_json
                                                                         does not claim it reaches a reader as 215 instead of -41, and a width alone cannot say
                                                                         which. A count has no such problem. */
                                                                      { IOTDATA_NODE_STATUS_REFUSED, 4, "refused" },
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
                                                                      /* AND THE VENDOR'S OWN, IF THERE ARE ANY. An application that defines
                                                                         IOTDATA_NODE_STATUS_KEYS_PROPRIETARY(X) before including this header gets its rows here, so a
                                                                         proprietary key RENDERS -- by name, with a width -- on the node that sends it and on the
                                                                         gateway that reads it. Both sides must define it; a reader that does not simply skips the key,
                                                                         which is what the 0x80 half means.

                                                                         COMPILE TIME AND NOT AN ATTACH, deliberately: this header holds eight const tables and NO
                                                                         mutable state, and a registration pointer would have made it the first. It is also config's
                                                                         own shape -- define the X-macro, include the header, the table expands -- so there is one
                                                                         mechanism in this tree for "the application contributes rows", not two. */
                                                                      IOTDATA_NODE_STATUS_KEYS_PROPRIETARY(IOTDATA_NODE_KEYDEF_ROW) };

/* AND THE 0x80 RULE IS ENFORCED, not just written down: the same list expands a second time into
   static assertions. A vendor who numbers a key in the system half is told at compile time, on the
   row, rather than discovering it when a system key is added underneath theirs. */
IOTDATA_NODE_STATUS_KEYS_PROPRIETARY(IOTDATA_NODE_KEYDEF_ASSERT_PROPRIETARY)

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
    /* VARIABLE, like `report`, and for the same reason: as many 4-byte rows as the policy carries,
       where an empty value clears it. ADDED 2026-12-06, LATE -- the key was defined and the policy
       was live on hardware for a day with no row here, so a published policy rendered as "0x03" and
       `sett filter` resolved to nothing. The WRITE path hid it: the gateway hand-parses `filter=` in
       ctrl_settings_build, so the only broken direction was reading, which nothing asserted. A key
       defined without its keydef is invisible to every name-driven path at once. */
    { IOTDATA_NODE_SETTINGS_FILTER, IOTDATA_NODE_WIDTH_VARIABLE, "filter" },
};

static const iotdata_node_keydef_t iotdata_node_tlv_keys_diagnostics[] = {
    { IOTDATA_NODE_DIAGNOSTICS_TYPE, 1, "type" },
    { IOTDATA_NODE_DIAGNOSTICS_DATA, IOTDATA_NODE_WIDTH_VARIABLE, "data" },
    /* THE RECORDER'S STATE, from a node: among the default keys, so an empty question is answered with it (stage 4b) */
    { IOTDATA_NODE_DIAGNOSTICS_STATE, 1, "state" },
    { IOTDATA_NODE_DIAGNOSTICS_SYNC, IOTDATA_NODE_WIDTH_VARIABLE, "sync" }, /* eight bytes, and a later field at the end */
    { IOTDATA_NODE_DIAGNOSTICS_HELD, 4, "held" },
    { IOTDATA_NODE_DIAGNOSTICS_OLDEST, 4, "oldest" },
    { IOTDATA_NODE_DIAGNOSTICS_NEXT, 4, "next" },
    { IOTDATA_NODE_DIAGNOSTICS_MARK, 4, "mark" },
    /* THE CONTROLS, which travel TO a node (I.88). VARIABLE where a value may be absent or shorter: FETCH's and DUMP's
       two numbers and CLEAR's one are each optional, so a fixed width would refuse the ordinary case. */
    { IOTDATA_NODE_DIAGNOSTICS_ENABLE, 1, "enable" },
    { IOTDATA_NODE_DIAGNOSTICS_TRACE, 2, "trace" },
    { IOTDATA_NODE_DIAGNOSTICS_FETCH, IOTDATA_NODE_WIDTH_VARIABLE, "fetch" }, /* 0, 4 or 6 bytes: [from i32[, many u16]] */
    { IOTDATA_NODE_DIAGNOSTICS_DUMP, IOTDATA_NODE_WIDTH_VARIABLE, "dump" },   /* the same */
    { IOTDATA_NODE_DIAGNOSTICS_CLEAR, IOTDATA_NODE_WIDTH_VARIABLE, "clear" }, /* 0 or 4 bytes: [until u32] */
    { IOTDATA_NODE_DIAGNOSTICS_INJECT, 1, "inject" },
    /* THE SETTINGS, which travel both ways: written TO a node, and read FROM one (I.88, stage 1b) */
    { IOTDATA_NODE_DIAGNOSTICS_ENABLED, 1, "enabled" },
    { IOTDATA_NODE_DIAGNOSTICS_MAX_SECONDS, 4, "max-seconds" },
    { IOTDATA_NODE_DIAGNOSTICS_MAX_RECORDS, 4, "max-records" },
    { IOTDATA_NODE_DIAGNOSTICS_MAX_BYTES, 4, "max-bytes" },
    { IOTDATA_NODE_DIAGNOSTICS_DATA_DEFAULT, 2, "data-default" }, /* stage 3b as report-max; stage 4f */
    { IOTDATA_NODE_DIAGNOSTICS_DETAIL, 2, "detail" },
    { IOTDATA_NODE_DIAGNOSTICS_FILTER, IOTDATA_NODE_WIDTH_VARIABLE, "filter" }, /* a string, 0..48 (2026-12-22) */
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
    case IOTDATA_NODE_TLV_REQUEST:
        return "request";
    case IOTDATA_TLV_TYPE_PARTIAL:
        return "partial";
    default:
        return NULL; /* proprietary or unassigned */
    }
}

/* THE ONE SPELLING RULE, for every name this header resolves: case does not matter and '-' and '_'
   are the same character. It was written out inside iotdata_node_tlv_from_name() and is now shared,
   because a KEY name has to be matched exactly as forgivingly as a TYPE name -- a console types
   `vers node-peers` and a JSON request writes `node_peers`, and neither is a different question. */
static inline bool _iotdata_node_name_same(const char *a, const char *b) {
    if (a && b) {
        while (*a != '\0' && *b != '\0' && (((*a | 0x20) == (*b | 0x20)) || ((*a == '-' || *a == '_') && (*b == '-' || *b == '_'))))
            a++, b++;
        return *a == '\0' && *b == '\0';
    }
    return false;
}

static inline int iotdata_node_tlv_from_name(const char *const want) {
    for (uint8_t t = 0; want && t < IOTDATA_NODE_TLV_SYSTEM_COUNT; t++) {
        if (!iotdata_node_tlv_is_reportable(t))
            continue;
        if (_iotdata_node_name_same(iotdata_node_tlv_name(t), want))
            return (int)t;
    }
    return -1;
}

/* The subject vocabulary, declared beside the subjects themselves. A subject that is a type is
   named by the type, so these two carry only what a type cannot: the subjects that are NOT types. */
static inline const char *iotdata_node_subject_name(const uint8_t subject) {
    switch (subject) {
    case IOTDATA_NODE_SUBJECT_NODE:
        return "node";
    case IOTDATA_NODE_SUBJECT_MESH:
        return "mesh";
    case IOTDATA_NODE_SUBJECT_STORE:
        return "store";
    default:
        return iotdata_node_subject_is_type(subject) ? iotdata_node_tlv_name(subject) : NULL;
    }
}

static inline int iotdata_node_subject_from_name(const char *const want) {
    if (!want)
        return -1;
    if (_iotdata_node_name_same("node", want))
        return (int)IOTDATA_NODE_SUBJECT_NODE;
    if (_iotdata_node_name_same("mesh", want))
        return (int)IOTDATA_NODE_SUBJECT_MESH;
    if (_iotdata_node_name_same("store", want))
        return (int)IOTDATA_NODE_SUBJECT_STORE;
    return iotdata_node_tlv_from_name(want);
}

/* THE KEY TABLE OF A TYPE, or NULL for a type that HAS NO ENUMERABLE KEY VOCABULARY. Three kinds
   of type answer NULL and they are not the same kind of nothing:
     - CONTENT is not a kvr at all: packed positional behind a 32-bit header.
     - DISCRIMINATOR is opaque bytes with no keys to have.
     - REQUEST and CONTROL key by SUBJECT, and the subject space is OPEN -- a vendor subject at
       0x90 is a valid key of both that no table here could ever list. Their vocabulary is
       iotdata_node_subject_name() and its inverse, and iotdata_node_tlv_key_name() /
       _key_width() / _key_from_name() route to it, so a CALLER of those three needs to know none
       of this. Only a caller that wants to ENUMERATE does, and for these two it must walk the
       subject space instead. */
static inline const iotdata_node_keydef_t *iotdata_node_tlv_keys(const uint8_t type, size_t *count) {
#define IOTDATA_NODE_KEYS_RET(tbl) \
    do { \
        if (count) \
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
    case IOTDATA_NODE_TLV_STATUS:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_status);
    case IOTDATA_NODE_TLV_CONFIG:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_config);
    case IOTDATA_NODE_TLV_SETTINGS:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_settings);
    case IOTDATA_NODE_TLV_DIAGNOSTICS:
        IOTDATA_NODE_KEYS_RET(iotdata_node_tlv_keys_diagnostics);
    default:
        if (count)
            *count = 0;
        return NULL;
    }
#undef IOTDATA_NODE_KEYS_RET
}

/* THE KEY A TABLE IS ADDRESSED BY, which is the key itself for every subject but one. VARIANT
   packs an index into the low nibble, so its table holds one row per FLAVOUR and the index is
   masked off here -- in ONE place, so key_name() and key_width() cannot disagree about it, which
   is the same reason iotdata_node_tlv_keys_by_subject() is a named predicate rather than a
   condition written out twice. */
static inline uint8_t __iotdata_node_tlv_key_canon(const uint8_t type, const uint8_t key) {
    return (type == IOTDATA_NODE_TLV_VARIANT) ? (uint8_t)(iotdata_node_variant_key_flavour(key) | IOTDATA_NODE_VARIANT_INDEX_ALL) : key;
}

static inline const iotdata_node_keydef_t *__iotdata_node_tlv_keydef(const uint8_t type, const uint8_t key) {
    size_t n = 0;
    const iotdata_node_keydef_t *const tbl = iotdata_node_tlv_keys(type, &n);
    const uint8_t want = __iotdata_node_tlv_key_canon(type, key);
    for (size_t i = 0; tbl && i < n; i++)
        if (tbl[i].key == want)
            return &tbl[i];
    return NULL;
}

/* IS THIS TYPE KEYED BY SUBJECT -- REQUEST, AND ONLY REQUEST since 2026-12-06. It was the pair of
   them, and dropping CONTROL is not a tidy-up: a CONTROL key is an APPLICATION's, drawn from a space
   the protocol knows nothing about, so running it through iotdata_node_subject_name() does not fail
   to name it -- it names it WRONGLY, with whatever subject happens to share the number.
   THAT IS NOT HYPOTHETICAL. The relay's one application command is key 0x00, and 0x00 is the
   RECEIVE TLV, so its CONTROL inventory published as `{"receive":true}` -- a manager reading that
   JSON is told the node accepts a command it has never heard of, under the name of a report. Caught
   on hardware the same day the verbs moved out; see iotdata-testing/platform/node/test_13_control.sh.
   An application key therefore has NO name here, and the callers fall back to `0x%02X`, which is the
   honest answer: the key's meaning lives in the device's own documentation. */
static inline bool iotdata_node_tlv_keys_by_subject(const uint8_t type) {
    return type == IOTDATA_NODE_TLV_REQUEST;
}

static inline const char *iotdata_node_tlv_key_name(const uint8_t type, const uint8_t key) {
    if (iotdata_node_tlv_keys_by_subject(type))
        return iotdata_node_subject_name(key);
    const iotdata_node_keydef_t *const d = __iotdata_node_tlv_keydef(type, key);
    return d ? d->name : NULL;
}

/* EVERY SUBJECT KEY IS VARIABLE and says so rather than falling through to the default: a
   selection and an argument list are both as long as they need to be, and a reader that asks is
   owed an answer that was decided rather than one that was left over. */
static inline uint8_t iotdata_node_tlv_key_width(const uint8_t type, const uint8_t key) {
    if (iotdata_node_tlv_keys_by_subject(type))
        return IOTDATA_NODE_WIDTH_VARIABLE;
    const iotdata_node_keydef_t *const d = __iotdata_node_tlv_keydef(type, key);
    return d ? d->width : IOTDATA_NODE_WIDTH_VARIABLE;
}

/* -------------------------------------------------------------------------
 * A SELECTION IS A LIST OF KEYS, and the KEY TABLE ABOVE IS ITS VOCABULARY (decided 2026-11-26)
 *
 * Every kvr-encoded subject answers the same question -- "which of your keys do you want?" -- and
 * until now only SETTINGS could be asked it. VERSION could not, which made "tell me just your
 * serial" unsayable in the one place this header already says it should be sayable (see CONTROL
 * keys: "Now it is [ VERSION ][ SERIAL ]").
 *
 * SO THE SELECTION BYTES ARE KEY NUMBERS, straight out of the table above, and an EMPTY selection
 * is every key. That is SETTINGS' shape, made general, and it needs no new vocabulary anywhere: a
 * subject that gains keys gains the words to select them in the same edit.
 *
 * WHY A LIST AND NOT A MASK, which was the other candidate: STATUS has forty keys and the mesh
 * group alone starts at 0x40, so a mask cannot address them at all -- and a selection that works
 * for the small subjects and not the large one is a second mechanism waiting to be written. A list
 * costs one byte per key asked for and scales to every subject the protocol has.
 *
 * A SUBJECT WITH A SCOPE OF ITS OWN KEEPS IT AT sel[0] and its keys follow -- `[scope][key]*`, the
 * shape CONTENT's `[scope][id:u24]*` already has -- so such a subject reads the keys from
 * `sel + 1, sellen - 1`. Which subjects those are is TABLE 2a in this header, and the two kinds are
 * worth telling apart: a SCOPE is a part of the subject the subject itself names (STATUS's groups,
 * CONTENT's manifests-or-items), while a KEY is one field of the answer. STATUS has both because
 * forty keys need a coarser unit; VERSION has six and needs none.
 *
 * AND A RULE CARRIES A KEY WINDOW, because a rule's `scope` is a fixed u16 and cannot hold a list
 * -- so the window-to-list projection lives in the scheduler, where a rule becomes a request. The
 * window is [base:u8][mask:u8]: bit N of the low byte is key `base + N`, so a base of 0 makes bit
 * N key N -- which is how every pre-window rule's mask keeps meaning what it meant.
 *
 * VARIANT IS NOW THE SUBJECT THAT SHOWS WHY THE BASE EARNS ITS BYTE. Its keys are
 * [flavour:3][variant:4], 45 of them, so a zero-anchored mask would reach variants 0..7 of the ids
 * flavour and nothing else -- not one label, not one name, and not variants 8..14 at all. With a
 * base, one window says "the labels of variants 0, 1 and 2" (base 0x10, mask 0b111) or, pointed at
 * index 15, "every variant's ids" (base 0x0F, mask 0x01), which is what the seeded startup rule
 * uses. VARIANT's old WANT_ENTRY / WANT_NAMES masks were retired with the key split rather than
 * redefined: `1u << KEY` worked only while the keys were 0 and 1, and a macro that still compiled
 * would have meant something different.
 *
 * THE BASE IS WHAT MAKES IT GENERAL, and a bare mask is what made it not. Keys are halved
 * system/proprietary at bit 7, so a mask anchored at key 0 reaches keys 0..15 and no further --
 * which is every key of VERSION, VARIANT and SETTINGS, and NOT ONE KEY of CONFIG, whose system
 * half is reserved and empty so that a device's own rows live at 0x80..0xFF. It also misses
 * STATUS's mesh keys at 0x40 and any vendor subject that numbered its keys where this header tells
 * it to. A mechanism that serves the three small subjects and none of the escape hatches is not a
 * general mechanism, and the vendor row of TABLE 2a promises one.
 *
 * WHAT IT CANNOT SAY, said plainly: two keys more than seven apart. That is a dimensioning limit
 * of a fixed record, not a property of the protocol -- the REQUEST axis carries an unbounded list
 * and is where such a question belongs. A rule that needs two windows is two rules.
 * ----------------------------------------------------------------------- */

/* HOW LONG A KEY LIST A RULE CAN PRODUCE -- eight, because a rule names keys as a WINDOW: one byte
   of base and one byte of mask (iotdata_node_select_from_key_window). A selection arriving as a
   REQUEST is bounded by the frame instead and has its own, LARGER bound where the builder lives
   (IOTDATA_NODE_CONTROL_KEYS_MAX) -- the two must not be the same constant, because a request has
   to be able to say by hand more than a rule can say by window. */
#define IOTDATA_NODE_SELECT_KEYS_MAX 8

/* The key a NAME means, within one type's vocabulary, or -1 for a word that is not one of its
   keys. The spelling rule is _iotdata_node_name_same()'s, shared with the type names. */
/* A VARIANT WORD MAY CARRY AN INDEX: `labels` is every variant's labels and `labels:3` is variant
 * 3's. Added with the key split (2026-12-03), because otherwise the whole point of that split --
 * "ask about one variant" -- was sayable only by a caller composing raw key bytes, which a console
 * operator and a manager tool are not. A colon cannot collide with a key name, and the index is
 * DECIMAL because the thing on the other side of it is a variant number an operator reads off a
 * log line, not a bitfield.
 *
 * 15 IS REFUSED HERE even though it is a legal key: it is the wildcard, and the bare word already
 * means that. `labels:15` would be a second spelling of `labels`, and two spellings of one thing is
 * how a vocabulary starts disagreeing with itself. Returns -1, which the caller reports as an
 * unknown word -- naming it, which is what makes a bench typo cost one command.
 *
 * Out-of-range (>14) is refused for the same reason it would be anywhere: a variant number is
 * 0..14 and a key composed from 23 would silently address variant 7. */
static inline int _iotdata_node_variant_key_from_name(const char *const want) {
    const char *const colon = strchr(want, ':');
    size_t n = 0;
    const iotdata_node_keydef_t *const tbl = iotdata_node_tlv_keys(IOTDATA_NODE_TLV_VARIANT, &n);
    const size_t head = colon ? (size_t)(colon - want) : strlen(want);
    for (size_t i = 0; tbl && i < n; i++) {
        if (tbl[i].name && strlen(tbl[i].name) == head && !strncmp(tbl[i].name, want, head)) {
            if (!colon)
                return (int)tbl[i].key; /* the bare word: this flavour of every variant */
            unsigned v = 0;
            const char *d = colon + 1;
            if (*d == '\0')
                return -1; /* `labels:` is not a question */
            for (; *d != '\0'; d++) {
                if (*d < '0' || *d > '9')
                    return -1;
                v = v * 10u + (unsigned)(*d - '0');
                if (v > (unsigned)IOTDATA_VARIANT_MAX)
                    return -1; /* includes 15, the wildcard, which the bare word already says */
            }
            return (int)IOTDATA_NODE_VARIANT_KEY(iotdata_node_variant_key_flavour(tbl[i].key), (uint8_t)v);
        }
    }
    return -1;
}

static inline int iotdata_node_tlv_key_from_name(const uint8_t type, const char *const want) {
    if (!want || *want == '\0')
        return -1;
    else if (iotdata_node_tlv_keys_by_subject(type))
        return iotdata_node_subject_from_name(want);
    else if (type == IOTDATA_NODE_TLV_VARIANT)
        return _iotdata_node_variant_key_from_name(want);
    size_t n = 0;
    const iotdata_node_keydef_t *const tbl = iotdata_node_tlv_keys(type, &n);
    for (size_t i = 0; tbl && i < n; i++)
        if (_iotdata_node_name_same(tbl[i].name, want))
            return (int)tbl[i].key;
    return -1;
}

/* DOES THIS SELECTION ADMIT THIS KEY? The one question an encoder asks, and the reason the answer
   for an EMPTY selection is YES: no selection means everything, so a builder that is not answering
   a qualified request is written exactly as it was before there were any. */
/* ONE APPEND INTO A CALLER'S BUFFER, which every STATUS group RENDERER spells as a local `_ADD'.
   Same reasoning as the gate below and the same shape: explicit arguments so it captures nothing,
   aliased locally so a field list reads as a field list. It clamps rather than truncating blind --
   snprintf returns what it WOULD have written, so advancing by that walks the cursor past the end
   and every later append gets a negative length. Three renderers share it (node, mesh, content) and
   a vendor group would be the fourth; a copy per header would be four copies of one rule. */
#define IOTDATA_NODE_STR_APPEND(out_, size_, at_, ...) \
    do { \
        const int _w = snprintf((out_) + (at_), (size_) - (at_), __VA_ARGS__); \
        if (_w > 0) \
            (at_) += ((size_t)_w < (size_) - (at_)) ? (size_t)_w : (size_) - (at_) - 1u; \
    } while (0)

/* ONE GATE PER FIELD, which every STATUS group encoder spells as a local `_ADD'. The LOGIC lives
   here, once, because the groups are three headers now (node, mesh, content) and a vendor's own
   makes four: a copy per header would be four copies of one rule. The arguments are explicit so
   this macro captures nothing from its call site; each group header then aliases it to a two-token
   `_ADD(fn, key, value)' and undefines the alias, which is what keeps a field list readable as a
   field list. An EMPTY key selection admits everything -- see iotdata_node_select_has_key below --
   so a scope-only request, which is every rule the scheduler projects, is unaffected. */
#define IOTDATA_NODE_KVR_ADD_SELECTED(kv_, sel_, sellen_, fn_, key_, ...) \
    do { \
        if (iotdata_node_select_has_key((sel_), (sellen_), (key_))) \
            iotdata_kvr_add_##fn_((kv_), (key_), __VA_ARGS__); \
    } while (0)
#define IOTDATA_NODE_KVR_ADD_SELECTED_ON_CONDITION(kv_, sel_, sellen_, cond_, fn_, key_, ...) \
    do { \
        if ((cond_) && iotdata_node_select_has_key((sel_), (sellen_), (key_))) \
            iotdata_kvr_add_##fn_((kv_), (key_), __VA_ARGS__); \
    } while (0)
#define IOTDATA_NODE_KVR_ADD(kv_, fn_, key_, ...) \
    do { \
        iotdata_kvr_add_##fn_((kv_), (key_), __VA_ARGS__); \
    } while (0)

static inline bool iotdata_node_select_has_key(const uint8_t *const sel, const size_t sellen, const uint8_t key) {
    if (!sel || sellen == 0)
        return true;
    for (size_t i = 0; i < sellen; i++)
        if (sel[i] == key)
            return true;
    return false;
}

/* WHETHER A DIAGNOSTICS SELECTION ASKS FOR THE RECORDS, which only one that NAMES DATA does (I.88, stage 4b).
   Empty is the default keys, as it is everywhere, and the records are not among them: see the DIAGNOSTICS
   keys above. So this is the one place "empty admits everything" is not the answer, and it is a function so
   that the three layers which build the answer ask one question rather than repeat the exception. */
static inline bool iotdata_node_diagnostics_names_data(const uint8_t *const sel, const size_t sellen) {
    return sel != NULL && sellen > 0u && iotdata_node_select_has_key(sel, sellen, IOTDATA_NODE_DIAGNOSTICS_DATA);
}

/* THERE WAS A SELECTION TEST FOR A 16-BIT ID HERE, and it is gone (2026-12-06).
   iotdata_node_select_has_id16() existed because CONFIG's addressing unit was a twelve-bit row id in
   two bytes while every other subject's was a one-byte key, and it had exactly one caller. CONFIG's
   rows are kvr keys now, so the general mechanism IS the mechanism and this is one less shape for a
   reader to hold. What it was for is recorded in the row-id note above.
   Note what did NOT need it even then: CONTENT's object id is three bytes and never took a selection
   through here -- its requests scope by manifests-or-items, not by id. */

/* WAS ANYTHING ASKED FOR AT ALL -- which is not the same question as "is this key in it", and the
   difference is what lets a builder tell a REFUSAL from an EMPTY ANSWER: a selection naming only
   keys this node does not carry is a request that was understood and has nothing to say, while an
   empty selection asking for everything and getting nothing is a node with nothing. */
static inline bool iotdata_node_select_is_qualified(const uint8_t *const sel, const size_t sellen) {
    return sel && sellen > 0u;
}

/* COMPOSE A KEY WINDOW, so that a caller writing one into a rule's `scope` cannot get the order
   wrong -- base HIGH and mask LOW, for the reason spelled out below. Added when the seeded VARIANT
   rule needed one and the alternative was a magic 0x0F01 in another header. */
#define IOTDATA_NODE_SCOPE_WINDOW(base_, mask_) ((uint16_t)(((uint16_t)(base_) << 8) | (uint16_t)((mask_) & 0xFFu)))

/* A RULE'S SCOPE AS A SELECTION, for a subject whose parts ARE its keys: a KEY WINDOW, which is
 * [base:u8][mask:u8] big-endian -- bit N of the LOW byte is key `base + N`.
 *
 * A MASK ALONE WAS WRONG, AND NOT FOR BEING A MASK, which is the second answer of the same day.
 * Keys are halved system/proprietary AT BIT 7 everywhere in this protocol, so a mask ANCHORED AT
 * KEY 0 reaches 0x00..0x0F and that is the wrong sixteen: CONFIG's system half is RESERVED AND
 * EMPTY, so a device's own rows are 0x80..0xFF and a zero-anchored mask names NOT ONE OF THEM;
 * STATUS's mesh keys start at 0x40; and a VENDOR subject -- which TABLE 2a promises this whole
 * mechanism with `nothing to register in this header' -- numbers its keys from 0x80 if it follows
 * the convention this header states. A BASE fixes every one of those for one byte, and the byte
 * was already in the field and dead.
 *
 * WHICH ORDER, AND IT IS NOT A PREFERENCE: base HIGH, mask LOW. That is the only orientation under
 * which every value expressible before this change still means what it meant -- scope 0x0008 is
 * still `just the serial', which is what the VERSION row has said since it was written -- because
 * a base of 0 with a low-byte mask IS the old encoding, restricted to keys 0..7. The only values
 * whose reading changes are 0x0100..0xFFFF, the old bits 8..15, which named keys 8..15, which no
 * subject in this protocol has. So nothing in the field and nothing in the tree is reinterpreted.
 *
 * A MASK OF ZERO IS EVERY KEY and writes nothing, which the seam reads as the unqualified request.
 * It needs NO BIAS AND NO SENTINEL, which is the whole reason this shape wins over packing two key
 * numbers into the same two bytes: a rule selecting no keys at all would emit an empty report,
 * which is not a thing anybody means, so the encoding's own degenerate case is free to be the
 * useful one. (`[base][0]` with a non-zero base says `everything' redundantly. It is a likely typo
 * and is NOT refused here: refusing it needs the per-subject fact that this field is a key window
 * at all, which lives with the scheduler's projection and not in the settings validator.)
 *
 * IT NAMES AT MOST EIGHT KEYS, FROM ONE WINDOW, and that is a dimensioning limit said as one. A
 * rule is a fixed seven-byte record and two of those bytes are this. A question that straddles two
 * windows is two rules, or a REQUEST -- whose selection is a list bounded only by the frame, and
 * which is where the `everything except one key' questions actually get asked.
 *
 * Returns how many bytes were written, and writes NONE AT ALL if they would not all fit or if the
 * window runs off the end of the key space -- a TRUNCATED selection is a different question from
 * the one that was asked, and asking a smaller one quietly is how a report comes back short for a
 * reason nobody can see. */
static inline uint8_t iotdata_node_select_from_key_window(const uint16_t window, uint8_t *const out, const uint8_t outmax) {
    const uint8_t base = (uint8_t)(window >> 8), mask = (uint8_t)window;
    uint8_t n = 0;
    for (uint8_t i = 0; out && mask && i < 8u; i++)
        if (((mask >> i) & 1u) != 0u) {
            if (n >= outmax || (uint16_t)base + (uint16_t)i > 0xFFu)
                return 0u;
            out[n++] = (uint8_t)(base + i);
        }
    return n;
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
    uint16_t types;      /* bitmask, bit N = SYSTEM TLV type N; meaningless unless has_types */
    uint16_t kinds;      /* bitmask, bit N = CONTENT KIND N; meaningless unless has_kinds   */
    uint32_t delay_s;    /* until the window OPENS; 0, stated or not, means it is open now */
    bool has_duration, has_types, has_kinds, has_delay;
} iotdata_node_receive_t;

static inline void iotdata_node_receive_decode(const uint8_t *const kv, const size_t kvlen, iotdata_node_receive_t *const out) {
    *out = (iotdata_node_receive_t){ 0 };
    size_t cur = 0;
    uint8_t key, vlen;
    const uint8_t *val;
    while (iotdata_kvr_next(kv, kvlen, &cur, &key, &val, &vlen)) {
        if (key == IOTDATA_NODE_RECEIVE_DURATION_S) {
            out->duration_s = iotdata_kvr_u16(val, vlen, 0);
            out->has_duration = true;
        } else if (key == IOTDATA_NODE_RECEIVE_TYPES) {
            out->types = iotdata_kvr_u16(val, vlen, 0);
            out->has_types = true;
        } else if (key == IOTDATA_NODE_RECEIVE_KINDS) {
            out->kinds = iotdata_kvr_u16(val, vlen, 0);
            out->has_kinds = true;
        } else if (key == IOTDATA_NODE_RECEIVE_DELAY_S) {
            const uint32_t delay_s = iotdata_kvr_u32(val, vlen, 0);
            out->delay_s = (delay_s > IOTDATA_NODE_RECEIVE_DELAY_S_MAX) ? (uint32_t)IOTDATA_NODE_RECEIVE_DELAY_S_MAX : delay_s;
            out->has_delay = true;
        }
    }
}

/* Build a RECEIVE payload. Every argument's 0 is "unstated", and all of them unstated leaves the
   payload empty -- which is the complete message "listening, for anything".
   A zero delay is the ordinary case and says nothing BECAUSE it has nothing to say: the window is
   open now, which is what a reader of an absent key already concludes. The same is true of either
   mask: no bits set is no restriction, so the key does not go. */
/* THE ADVERT'S WORST CASE, STATED RATHER THAN GUESSED. Every kvr entry is key + len + value, so
   duration, types and kinds are 4 bytes each (u16) and delay is 6 (u32): 18 with all four present.
   Worth a name because the staging buffer in iotdata_node_receive_append() was `uint8_t kv[16]`
   under a comment that read "duration 4 + types 6 + delay 6: all three fit, so the advert cannot
   truncate" -- which forgot `kinds` and sized two of the three wrongly. It cannot truncate TODAY
   only because that caller passes types=0 and delay=0; the day a narrowed node also stated a delay
   it would have overflowed, and an overflow here returns 0, which encodes as an EMPTY advert that
   a holder reads as "listening, for anything, for a period I am not stating". A silent widening of
   the very thing being narrowed. */
#define IOTDATA_NODE_RECEIVE_BUILD_MAX 18u

static inline size_t iotdata_node_receive_build(uint8_t *const buf, const size_t size, const uint16_t duration_s, const uint16_t types, const uint16_t kinds, const uint32_t delay_s) {
    iotdata_kvr_t kv;
    iotdata_kvr_init(&kv, buf, size);
    if (duration_s != 0)
        iotdata_kvr_add_u16(&kv, IOTDATA_NODE_RECEIVE_DURATION_S, duration_s);
    if (types != 0)
        iotdata_kvr_add_u16(&kv, IOTDATA_NODE_RECEIVE_TYPES, types);
    if (kinds != (uint16_t)IOTDATA_CONTENT_KINDS_ANY)
        iotdata_kvr_add_u16(&kv, IOTDATA_NODE_RECEIVE_KINDS, kinds);
    if (delay_s != 0)
        iotdata_kvr_add_u32(&kv, IOTDATA_NODE_RECEIVE_DELAY_S, (delay_s > IOTDATA_NODE_RECEIVE_DELAY_S_MAX) ? (uint32_t)IOTDATA_NODE_RECEIVE_DELAY_S_MAX : delay_s);
    return !kv.overflow ? kv.len : 0;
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
            iotdata_node_receive_decode(dec->tlv[i].raw, dec->tlv[i].length, out);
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

/* And would it accept CONTENT of this KIND? Same rule, different vocabulary: an unstated or empty
   mask means no restriction, which is what every node says until somebody writes it a rule.
   WHOEVER ASKS THIS IS SAVING AIRTIME, not enforcing anything -- the receiving application screens
   what arrives regardless, and this only lets a sender not bother. */
static inline bool iotdata_node_receive_accepts_kind(const iotdata_node_receive_t *const r, const uint8_t kind) {
    if (!r->has_kinds || r->kinds == (uint16_t)IOTDATA_CONTENT_KINDS_ANY)
        return true;
    return (r->kinds & IOTDATA_CONTENT_KIND_BIT(kind)) != 0u;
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
#define IOTDATA_CONTENT_INVENTORY                   0x3 /* what this node HAS -- see below */

/* CONTENT'S SCOPE, and it is an ENUM rather than a bitmask (NOTES_CONTENT §15).
 *
 * The two questions a node can be asked about content are different questions with different
 * answers, and one request asks one of them: the ITEMS a node holds, or the MANIFESTS it can
 * state. An enum rather than a mask because a mask's 0 would have to mean "both", and both cannot
 * ride in one value -- each scope is its own sub-kind, so "both" is two answers and a caller that
 * wants both asks twice. ITEMS is 0 so that NO SELECTION lands on it: "what have you got" is the
 * question with no qualifier, and the items are the SUPERSET -- a node can hold an object that no
 * manifest describes, which is exactly why these are two scopes and not one.
 *
 * EACH SCOPE HAS ITS OWN ENTRY SHAPE, and the tag is what lets a reader know which before it
 * parses a byte: ITEMS repeats a FIXED 13-byte record (below), MANIFESTS repeats a COMPLETE
 * MANIFEST VALUE, variable length and self-delimiting. That asymmetry is the design and not an
 * accident -- see the INVENTORY codec at the end of this section.
 */
#define IOTDATA_NODE_CONTENT_SCOPE_ITEMS            0x00 /* what is HERE   -- the store, the default */
#define IOTDATA_NODE_CONTENT_SCOPE_MANIFESTS        0x01 /* what is OFFERED -- the offers table      */
#define IOTDATA_NODE_CONTENT_SCOPE_COUNT            0x02 /* and a scope beyond these is REFUSED, not emptied */

/* WHAT STATE AN OBJECT IS IN. CONTENT's own vocabulary, which STATUS borrowed while it carried the
   per-object table; the aliases above retire with that table. */
#define IOTDATA_CONTENT_STATE_HOLDING               0x00 /* complete and verified; can serve it   */
#define IOTDATA_CONTENT_STATE_FETCHING              0x01 /* incomplete, actively requesting       */
#define IOTDATA_CONTENT_STATE_CACHING               0x02 /* incomplete, accumulated passively     */
#define IOTDATA_CONTENT_STATE_FAILED                0x03 /* verification failed, or abandoned     */

/* Per OBJECT, not per node: a node may stage one object in RAM and another in its OTA partition.
   Without it, a half-finished transfer that will restart from nothing on the next power cycle is
   indistinguishable from one that will eventually complete. */
#define IOTDATA_CONTENT_INVENTORY_FLAG_PERSISTENT   0x01
/* A MANIFEST EXISTS FOR THIS ID -- the one cross-reference between the two scopes, and the reason
   it is one BIT rather than any manifest content: it says "there is more to learn, ask the
   manifests scope", without this record pretending to describe what it cannot. An item without it
   is one nothing has described: put there by cable, or produced by the node itself. */
#define IOTDATA_CONTENT_INVENTORY_FLAG_DESCRIBED    0x02

/* ONE ITEM ENTRY, thirteen bytes, repeated until the value is exhausted -- so there is no
 * entry count to disagree with the payload, the same derivation RANGES and CHUNKS make:
 *
 *   [0:2]   u24  id       the content-id
 *   [3]     u8   state    IOTDATA_CONTENT_STATE_*
 *   [4]     u8   flags    IOTDATA_CONTENT_INVENTORY_FLAG_*
 *   [5:7]   u24  size     BYTES the object IS. 0 = nothing here knows, which is the honest answer
 *                         for a file put here by cable with no manifest behind it.
 *   [8:10]  u24  held     BYTES actually present. held == size != 0 is complete.
 *   [11:12] u16  since_s  seconds since the last thing that MOVED -- a transfer's last write, or
 *                         the moment an offer was stated. 0 = settled, nothing to be stale about.
 *
 * BYTES, NOT CHUNKS, and this is the one place the record improves on the STATUS row it replaces:
 * a chunk count cannot recover an exact size, because the final chunk is short whenever the size
 * is not a multiple of 32 (§4), so `chunks x 32` over-states by up to 31 bytes. u24 is MANIFEST's
 * own `size` width and unit, so the two agree by construction.
 *
 * NO EXPIRY, and that is the store/manifest line: an expiry is a property of an OFFER, so it lives
 * in the manifests scope. This record says only what is HERE.
 */
#define IOTDATA_CONTENT_INVENTORY_ITEM_SIZE         13u
#define IOTDATA_CONTENT_INVENTORY_ALL               0x000000u /* the header id that means "not one object, all of them" */
/* ...and the one that means "the SET you named, and these are the members of it I know about". It
   sits at the OTHER end of the unassignable space from ALL, and deliberately: §4 makes both
   station 0x000 and station 0xFFF (which is BROADCAST) unavailable to an object, but 0x000xxx is
   already spoken for LOCALLY as the scratch namespace an insert stages into, while 0xFFFxxx is
   claimed by nothing at all. */
#define IOTDATA_CONTENT_INVENTORY_SET               0xFFFFFFu

#define IOTDATA_CONTENT_HEADER_SIZE                 4u
#define IOTDATA_CONTENT_MANIFEST_SIZE               22u /* the header, the six fixed fields, and a lone NUL */
#define IOTDATA_CONTENT_TAG_MAX                     0x0Fu
#define IOTDATA_CONTENT_ID_MAX                      0xFFFFFFu
/* TWO MEGABYTES, AND IT IS THE CHUNK INDEX THAT SETS IT -- not the size field, which is 24 bits
   wide and would happily carry 16MB. A CHUNKS/RANGES value addresses a chunk with a u16 (see
   iotdata_content_chunks_next, which reads `start` as u16) and a chunk is
   IOTDATA_CONTENT_CHUNK_BYTES, so the largest addressable object is 65536 x 32 = 0x200000 exactly.
   DO NOT RAISE THIS BACK TO 0xFFFFFF to match the field width. Before 2026-12-10 it was 0xFFFFFF,
   which let a manifest DECLARE an object whose upper chunks no range request could ever name: a
   transfer of one would have stalled at 2MB for ever, with every counter reporting health. Rejecting
   it at the manifest is the honest failure. To go above 2MB the WIRE has to change -- a wider chunk
   index -- and this constant follows that, never leads it. */
#define IOTDATA_CONTENT_SIZE_MAX                    0x200000u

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
/* The KIND vocabulary -- what an object is FOR, as against what it is wrapped in -- is up with
   IOTDATA_NODE_RECEIVE_KINDS, because the window mask that selects over it is parsed before this
   point in the file and a macro cannot be used before it is defined. It is CONTENT's vocabulary
   wherever it is written: IOTDATA_CONTENT_KIND_*. */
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
static inline size_t iotdata_content_header_encode(uint8_t *const buf, const size_t size, const uint8_t kind, const uint8_t tag, const uint32_t id) {
    if (buf && size >= (size_t)IOTDATA_CONTENT_HEADER_SIZE && kind <= 0x0Fu && tag <= (uint8_t)IOTDATA_CONTENT_TAG_MAX && id <= (uint32_t)IOTDATA_CONTENT_ID_MAX) {
        buf[0] = (uint8_t)((uint8_t)(kind << 4) | tag);
        iotdata_node_entry_put_u24(buf, 1, id);
        return (size_t)IOTDATA_CONTENT_HEADER_SIZE;
    }
    return 0;
}

/* Read it back. Any out pointer may be NULL -- a reader switching on the sub-kind wants only that
   one, and asking for the id before it knows what it is looking at would be premature. */
static inline bool iotdata_content_header_decode(const uint8_t *const val, const size_t vlen, uint8_t *const kind, uint8_t *const tag, uint32_t *const id) {
    if (!val || vlen < (size_t)IOTDATA_CONTENT_HEADER_SIZE)
        return false;
    if (kind)
        *kind = (uint8_t)(val[0] >> 4);
    if (tag)
        *tag = (uint8_t)(val[0] & 0x0Fu);
    if (id)
        *id = iotdata_node_entry_get_u24(val, 1);
    return true;
}

/* One MANIFEST TLV's value. Returns the length written, or 0 if it does not fit -- a manifest is
   never truncated to fit, because a half-stated offer is not a smaller offer. */
static inline size_t iotdata_content_manifest_encode(uint8_t *const buf, const size_t size, const iotdata_content_manifest_t *const m) {
    if (buf && m) {
        const char *const name = m->name ? m->name : "";
        const size_t nlen = strlen(name), need = (size_t)IOTDATA_CONTENT_MANIFEST_SIZE + nlen;
        if (need > size || m->size > (uint32_t)IOTDATA_CONTENT_SIZE_MAX || m->sig_id > (uint32_t)IOTDATA_CONTENT_ID_MAX)
            return 0;
        if (iotdata_content_header_encode(buf, size, (uint8_t)IOTDATA_CONTENT_MANIFEST, m->generation, m->id) == 0)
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
    return 0;
}

/* Read one back. A value LONGER than the manifest it states is accepted and its tail ignored:
   positional packing keeps a weak form of kvr's extensibility for nothing, because a field
   APPENDED after the name is simply never read by a decoder that stops when it has consumed what
   it knows. That is why new fields go at the end and never among these. */
static inline bool iotdata_content_manifest_decode(const uint8_t *const val, const size_t vlen, iotdata_content_manifest_t *const out) {
    uint8_t kind = 0, tag = 0;
    uint32_t id = 0;
    if (out && iotdata_content_header_decode(val, vlen, &kind, &tag, &id)) {
        if (kind == (uint8_t)IOTDATA_CONTENT_MANIFEST && vlen >= (size_t)IOTDATA_CONTENT_MANIFEST_SIZE) {
            /* THE TERMINATOR MUST FALL INSIDE THE VALUE, and finding it is the only scan here. A value
               with no NUL from offset 21 on is not a manifest: there is no length field to consult for a
               second opinion, which is precisely the property that choice was made for. */
            size_t n = 21u;
            while (n < vlen && val[n] != '\0')
                n++;
            /* AND THE CEILING ENCODE ENFORCES IS ENFORCED HERE TOO. §3 chose u24 for `size` knowing
               it has "headroom it will never use" -- the binding ceiling is §4's index at 2 MiB,
               while three bytes reach 16 MiB -- and encode() refuses anything above it. Decode did
               not, so that headroom was reachable from the air: a manifest could state EIGHT TIMES
               the protocol's own maximum and be recorded, and the node layer only ever refused a
               size of 0.
             *
             * WHY THAT MATTERS MORE THAN AN ORDINARY RANGE CHECK. A manifest is the one frame whose
               fields are acted upon with nothing to cross-check them against: a chunk is verified
               against the manifest, and the manifest against nothing. So a wrong size here is not
               one bad frame, it is a node sized, paced and budgeted for an object that does not
               exist -- the amplification that makes this field worth bounding at the format edge
               rather than in each of the three node layers that read it.
             *
             * SYMMETRY IS THE WHOLE ARGUMENT: a value this encoder would refuse to WRITE is not a
               manifest, so it is not one when read either. Both ends share the constant, so a
               future ceiling moves them together. */
            if (n < vlen && iotdata_node_entry_get_u24(val, 4) <= (uint32_t)IOTDATA_CONTENT_SIZE_MAX) {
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
        }
    }
    return false;
}

/* How many 32-byte chunks an object of this many bytes occupies -- the final one is short whenever
   the size is not a multiple of 32, and the wire has no special case for it (§4). 0 bytes is 0
   chunks, which is not a legal object but is the honest answer. */
static inline uint32_t iotdata_content_chunks_for(const uint32_t size) {
    return (size + (uint32_t)IOTDATA_CONTENT_CHUNK_BYTES - 1u) / (uint32_t)IOTDATA_CONTENT_CHUNK_BYTES;
}

/* -------------------------------------------------------------------------
 * CONTENT RANGES and CHUNKS codecs (NOTES_CONTENT §4, §5, §10)
 *
 *   RANGES : header | maxframes:4 | reserved:4 | [ start:u16, count:u8 ] * N
 *   CHUNKS : header |                            [ start:u16, count:u8, data ] * M
 *
 * NEITHER CARRIES A RANGE COUNT, because both are derivable and a count field could disagree with
 * the payload (§5). In RANGES `N = (vlen - 5) / 3`, the descriptor being a fixed three bytes. In
 * CHUNKS the runs are INTERLEAVED -- each one's data follows its own descriptor -- so the value
 * walks itself until the length is exhausted, a single-pass parse with nothing to contradict.
 *
 * A RANGE AND A RUN ARE THE SAME THREE BYTES, deliberately: a request names what it wants and a
 * response echoes what it served, so one descriptor and one accessor serve both and a responder
 * can copy a descriptor across without reformatting it. Hence one `iotdata_content_range_t` and
 * one IOTDATA_CONTENT_RANGE_SIZE for both sub-kinds.
 *
 * THE DATA OF A RUN IS ALWAYS count x 32 BYTES ON THE WIRE. §4's "the receiver clamps both from
 * the manifest's total size; the wire has no special case for either" can be read two ways and a
 * codec has to pick one; this was put to Matt and CONFIRMED 2026-12-10, in his words because a
 * chunk is always a regular size and the manifest states the real one anyway, so padding the last
 * chunk keeps it ANONYMOUSLY INTEROPERABLE and the trimming is done from the manifest.
 *
 * So: the final chunk of an object is short whenever the size is not a multiple of 32, and the
 * SENDER pads it out rather than shortening the run. The supporting reasons, in order:
 *
 *   - the walk stays self-delimiting with no outside knowledge, so a relay can parse and forward
 *     CHUNKS for an object whose manifest it has never seen -- which is the whole premise of a
 *     cache that answers promiscuously (§10);
 *   - a short tail would make TRUNCATED and FINAL indistinguishable, and the one thing a receiver
 *     must never do is write a partially-parsed frame into a store;
 *   - it costs at most 31 bytes ONCE PER OBJECT, against §5's frame table which already assumes a
 *     uniform 7 x 32 = 224.
 *
 * So `_run_put()` zero-pads a short tail and the RECEIVER clamps its writes at the object's end,
 * which it can do because it holds the manifest that told it the size. The padding is zeros rather
 * than anything else so that two holders answering the same request build the same bytes.
 * ----------------------------------------------------------------------- */

#define IOTDATA_CONTENT_RANGE_SIZE     3u  /* start:u16, count:u8 -- a range AND a run descriptor */
#define IOTDATA_CONTENT_RANGES_SIZE    5u  /* the smallest legal RANGES value: header + the maxframes byte */
#define IOTDATA_CONTENT_CHUNKS_SIZE    4u  /* the smallest legal CHUNKS value: the header alone */
#define IOTDATA_CONTENT_CHECK_SIZE     2u  /* a CRC-16, at the end of every CHUNKS value that carries data */
#define IOTDATA_CONTENT_MAXFRAMES_MAX  15u /* four bits, and 0 means 1 -- see below */
#define IOTDATA_CONTENT_RUN_CHUNKS_MAX 255u

/* One contiguous run of chunks, by chunk index. Both sub-kinds use it (above). */
typedef struct {
    uint16_t start; /* chunk index, so byte offset start x 32 */
    uint8_t count;  /* chunks, 1..255; 0 is a run that asks for nothing and is refused */
} iotdata_content_range_t;

/* How many ranges a RANGES value carries. THE LENGTH IS THE ONLY INPUT, as it is for an inventory
   item -- and the remainder of an inexact division is ignored, which keeps the same weak
   positional extensibility: a field appended after the descriptors is skipped by this reader. */
static inline size_t iotdata_content_ranges_count(const size_t vlen) {
    return (vlen >= (size_t)IOTDATA_CONTENT_RANGES_SIZE) ? (vlen - (size_t)IOTDATA_CONTENT_RANGES_SIZE) / (size_t)IOTDATA_CONTENT_RANGE_SIZE : 0u;
}

/* How many ranges fit in a value of `room` bytes -- what a requester asks before it starts. */
static inline size_t iotdata_content_ranges_capacity(const size_t room) {
    return iotdata_content_ranges_count(room);
}

/* Build a RANGES value. Returns the length written, or 0.
 *
 * `maxframes` is CLAMPED rather than refused, and that is a deliberate asymmetry with the tag,
 * which is refused when it overflows its nibble (`_header_encode`). A tag too big to encode is a
 * WRONG value and the caller has a bug; a maxframes too big to encode is a CEILING too generous to
 * state, and the most that can be said of it -- "as many as you can" -- is exactly 15. Refusing to
 * send a request because the requester's window happened to be roomy would be absurd. 0 is passed
 * through as 0 and reads back as 1, so a caller that forgot the field asks conservatively (§5). */
static inline size_t iotdata_content_ranges_encode(uint8_t *const buf, const size_t size, const uint8_t tag, const uint32_t id, const uint8_t maxframes, const iotdata_content_range_t *const r, const size_t n) {
    if (buf == NULL || (n > 0u && r == NULL))
        return 0;
    const size_t need = (size_t)IOTDATA_CONTENT_RANGES_SIZE + n * (size_t)IOTDATA_CONTENT_RANGE_SIZE;
    if (need > size)
        return 0;
    for (size_t i = 0; i < n; i++) /* A RUN OF NOTHING IS NOT A REQUEST, and one bad descriptor
                                      refuses the whole value rather than being dropped from it:
                                      the requester would otherwise wait for chunks it never asked
                                      for. Checked BEFORE anything is written. */
        if (r[i].count == 0u)
            return 0;
    if (iotdata_content_header_encode(buf, size, (uint8_t)IOTDATA_CONTENT_RANGES, tag, id) == 0)
        return 0;
    buf[4] = (uint8_t)(((maxframes > (uint8_t)IOTDATA_CONTENT_MAXFRAMES_MAX) ? (uint8_t)IOTDATA_CONTENT_MAXFRAMES_MAX : maxframes) << 4);
    /* The low nibble is reserved and written ZERO. That is hygiene and not a guarantee: a reader
       owes the spare bits nothing and `_maxframes()` below does not look at them. */
    for (size_t i = 0; i < n; i++) {
        const size_t at = (size_t)IOTDATA_CONTENT_RANGES_SIZE + i * (size_t)IOTDATA_CONTENT_RANGE_SIZE;
        iotdata_node_entry_put_u16(buf, at, r[i].start);
        iotdata_node_entry_put_u8(buf, at + 2, r[i].count);
    }
    return need;
}

/* The response ceiling this request states, RESOLVED: 0 means 1, 1-15 mean themselves (§5). The
   resolution lives here so that no responder re-implements it -- and a test that wants the raw
   nibble can read val[4] >> 4, which is the only place the distinction is visible. A value too
   short to carry the byte reads as 1, which is the same conservative answer. */
static inline uint8_t iotdata_content_ranges_maxframes(const uint8_t *const val, const size_t vlen) {
    if (val == NULL || vlen < (size_t)IOTDATA_CONTENT_RANGES_SIZE)
        return 1u;
    const uint8_t n = (uint8_t)(val[4] >> 4);
    return (n == 0u) ? 1u : n;
}

/* Range `index` of a RANGES value. */
static inline bool iotdata_content_ranges_get(const uint8_t *const val, const size_t vlen, const size_t index, iotdata_content_range_t *const out) {
    const size_t at = (size_t)IOTDATA_CONTENT_RANGES_SIZE + index * (size_t)IOTDATA_CONTENT_RANGE_SIZE;
    if (val && out && at + (size_t)IOTDATA_CONTENT_RANGE_SIZE <= vlen) {
        out->start = iotdata_node_entry_get_u16(val, at);
        out->count = val[at + 2];
        return out->count != 0u; /* and a zero-count descriptor is refused on the way IN as well */
    }
    return false;
}

/* ---- CHUNKS, which is BUILT A RUN AT A TIME because that is how a responder reads a store ----
 *
 * AND CLOSED WITH A CHECK OF ITS OWN (I.59), over everything in front of it. The radio's check is no use to us: an E22 makes
 * it, tests it and throws it away, and puts a wrong byte in afterwards, about once in 500 content frames. A frame of data
 * is one of a hundred that make an object, so without this the first to notice is the sum over all of them.
 *
 * CRC-16/ARC, and a CRC because of what it promises: every burst of up to sixteen bits is found, and one wrong byte
 * is a burst of at most eight. It is there for that, so there is no size of object at which it wears thin. Not the
 * polynomial the radio uses, for the reason NOTES_CONTENT §7 gives. Its published check value is 0xBB3D. */
static inline uint16_t iotdata_content_check(const uint8_t *const buf, const size_t len) {
    uint16_t crc = 0u;
    for (size_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (uint16_t)((crc & 1u) ? (crc >> 1) ^ 0xA001u : crc >> 1);
    }
    return crc;
}

/* Start a CHUNKS value: the header, and nothing else. Returns 4, or 0. */
static inline size_t iotdata_content_chunks_begin(uint8_t *const buf, const size_t size, const uint8_t tag, const uint32_t id) {
    return iotdata_content_header_encode(buf, size, (uint8_t)IOTDATA_CONTENT_CHUNKS, tag, id);
}

/* How many chunks fit in a NEW run occupying `room` bytes -- what a responder asks before it reads
   anything out of its store, since the answer bounds the read. The descriptor is charged for,
   which is why this is not simply room / 32: a run of nothing is not a run (§5's frame table --
   one run of 7 is 240 of 240, two runs of 6 is 211, and an eighth chunk is unreachable either
   way), and so is the check that closes the value. Capped at 255 because `count` is a u8. */
static inline uint8_t iotdata_content_chunks_capacity(const size_t room) {
    if (room <= (size_t)IOTDATA_CONTENT_RANGE_SIZE + (size_t)IOTDATA_CONTENT_CHECK_SIZE)
        return 0u;
    const size_t n = (room - (size_t)IOTDATA_CONTENT_RANGE_SIZE - (size_t)IOTDATA_CONTENT_CHECK_SIZE) / (size_t)IOTDATA_CONTENT_CHUNK_BYTES;
    return (n > (size_t)IOTDATA_CONTENT_RUN_CHUNKS_MAX) ? (uint8_t)IOTDATA_CONTENT_RUN_CHUNKS_MAX : (uint8_t)n;
}

/* Append one run at `at`, the running length of the value so far. Returns the bytes written -- so
   a builder does `at += _run_put(...)` and a 0 means the run did not fit and NOTHING was written.
 *
 * `dlen` MAY BE SHORT OF count x 32, and only for the run that contains the object's final chunk:
 * the remainder is zero-padded here (see the note at the top of this section). It may not EXCEED
 * it, which would be a caller that miscounted. */
static inline size_t iotdata_content_chunks_run_put(uint8_t *const buf, const size_t size, const size_t at, const uint16_t start, const uint8_t count, const void *const data, const size_t dlen) {
    if (buf == NULL || data == NULL || count == 0u)
        return 0;
    const size_t span = (size_t)count * (size_t)IOTDATA_CONTENT_CHUNK_BYTES;
    const size_t need = (size_t)IOTDATA_CONTENT_RANGE_SIZE + span;
    if (dlen > span || at < (size_t)IOTDATA_CONTENT_CHUNKS_SIZE || at + need > size)
        return 0;
    iotdata_node_entry_put_u16(buf, at, start);
    iotdata_node_entry_put_u8(buf, at + 2, count);
    memcpy(&buf[at + (size_t)IOTDATA_CONTENT_RANGE_SIZE], data, dlen);
    if (dlen < span)
        memset(&buf[at + (size_t)IOTDATA_CONTENT_RANGE_SIZE + dlen], 0, span - dlen);
    return need;
}

/* Close a value that carries data: `at` is its length so far. Returns the 2 bytes it wrote, or 0 -- there was no room, or there
   is nothing in it to check. A header with no runs stays the four bytes it is. */
static inline size_t iotdata_content_chunks_end(uint8_t *const buf, const size_t size, const size_t at) {
    if (buf == NULL || at <= (size_t)IOTDATA_CONTENT_CHUNKS_SIZE || at + (size_t)IOTDATA_CONTENT_CHECK_SIZE > size)
        return 0;
    iotdata_node_entry_put_u16(buf, at, iotdata_content_check(buf, at));
    return (size_t)IOTDATA_CONTENT_CHECK_SIZE;
}

/* Walk a CHUNKS value. `*cursor` is the caller's and starts at 0, which cannot collide with a real
   run offset because the header occupies the first four bytes -- the same trick the inventory walk
   makes. `*data` POINTS INTO `val`, uncopied, and is count x 32 bytes long.
 *
 * Returns false when the value is exhausted AND when a run does not fit, which are deliberately
 * indistinguishable here: a reader that needs to tell them apart calls `_valid()` FIRST and then
 * walks a value it already knows is whole. That ordering is the point -- it is what stops a
 * truncated frame being written into a store one good run at a time. */
static inline bool iotdata_content_chunks_next(const uint8_t *const val, const size_t vlen, size_t *const cursor, uint16_t *const start, uint8_t *const count, const uint8_t **const data) {
    if (val == NULL || cursor == NULL)
        return false;
    const size_t at = (*cursor == 0u) ? (size_t)IOTDATA_CONTENT_CHUNKS_SIZE : *cursor;
    if (at + (size_t)IOTDATA_CONTENT_RANGE_SIZE > vlen)
        return false;
    const uint8_t n = val[at + 2];
    const size_t span = (size_t)n * (size_t)IOTDATA_CONTENT_CHUNK_BYTES;
    if (n == 0u || at + (size_t)IOTDATA_CONTENT_RANGE_SIZE + span > vlen)
        return false;
    if (start)
        *start = iotdata_node_entry_get_u16(val, at);
    if (count)
        *count = n;
    if (data)
        *data = &val[at + (size_t)IOTDATA_CONTENT_RANGE_SIZE];
    *cursor = at + (size_t)IOTDATA_CONTENT_RANGE_SIZE + span;
    return true;
}

/* Does this CHUNKS value end exactly on a run boundary, with a check behind it that agrees? A receiver asks BEFORE it
   writes a byte (see above). A value of just the header is VALID and carries nothing -- that is a responder
   saying it served none of what was asked, which §5 explicitly allows it to do. (The walk needs no telling that the
   check is there: two bytes are less than a descriptor, so it ends by itself.) */
static inline bool iotdata_content_chunks_valid(const uint8_t *const val, const size_t vlen) {
    if (val == NULL || vlen < (size_t)IOTDATA_CONTENT_CHUNKS_SIZE)
        return false;
    size_t cursor = 0u, last = (size_t)IOTDATA_CONTENT_CHUNKS_SIZE;
    while (iotdata_content_chunks_next(val, vlen, &cursor, NULL, NULL, NULL))
        last = cursor;
    if (last == (size_t)IOTDATA_CONTENT_CHUNKS_SIZE)
        return last == vlen;
    return last + (size_t)IOTDATA_CONTENT_CHECK_SIZE == vlen && iotdata_node_entry_get_u16(val, last) == iotdata_content_check(val, last);
}

/* How many runs, and how many chunks in total, a CHUNKS value carries -- by walking, because there
   is no other way to know. Either out may be NULL. Walks even an invalid value, reporting what it
   could read, so a caller that wants the distinction asks `_valid()`. */
static inline void iotdata_content_chunks_tally(const uint8_t *const val, const size_t vlen, size_t *const runs, size_t *const chunks) {
    size_t cursor = 0u, r = 0u, c = 0u;
    uint8_t n = 0;
    while (iotdata_content_chunks_next(val, vlen, &cursor, NULL, &n, NULL)) {
        r++;
        c += n;
    }
    if (runs)
        *runs = r;
    if (chunks)
        *chunks = c;
}

/* -------------------------------------------------------------------------
 * CONTENT INVENTORY codec (NOTES_CONTENT §15)
 *
 * The header's `id` is the SELECTION rather than a subject, and it has three readings:
 *
 *   INVENTORY_ALL (0)  everything in this scope. Free, because §4 already makes 0x000xxx
 *                      unassignable, so 0 was never available to mean an object -- the same
 *                      property SIG_NONE relies on.
 *   a content-id       one object, named. A SET OF ONE IS THIS CASE, because three bytes can name
 *                      it and naming it is strictly better than saying "a set".
 *   INVENTORY_SET      two or more, as asked for. It cannot name them -- that is what the entries
 *                      are -- and it does not have to: what a reader needs from the header is to
 *                      know the list is NARROWED, and the asker already knows what it asked.
 *
 * THAT THIRD READING IS WHAT STOPS A SET ANSWER BEING MISTAKEN FOR AN INVENTORY. Without it a
 * narrowed answer would have to travel as ALL, and anything caching "this is what that node holds"
 * -- a gateway's last-known table, a relay's view of a peer -- would record a selection as a
 * complete picture and be wrong in the one direction that does not announce itself.
 *
 * The `tag` is the SCOPE, so a reader knows which question it is holding the answer to before it
 * parses a byte of it.
 *
 * TWO SCOPES, TWO ENTRY SHAPES, AND ONLY ONE OF THEM IS NEW:
 *
 *   ITEMS      header | [ id:u24 state:u8 flags:u8 size:u24 held:u24 since_s:u16 ] * N
 *   MANIFESTS  header | [ a COMPLETE MANIFEST VALUE ] * N
 *
 * THE MANIFESTS SCOPE INVENTS NO RECORD. A manifest already has exactly one wire form -- the
 * MANIFEST sub-kind's own value, header and all -- and a listing is a list of those, nested. A
 * second, flatter "manifest digest" was the obvious alternative and is the mistake this whole
 * section exists to avoid: two encodings of the same facts, free to disagree, and the leaner one
 * could not carry the NAME at all, which is most of what makes a manifest descriptive.
 *
 * It needs no delimiter either, because a manifest value already is self-delimiting: 21 fixed
 * bytes and then a NUL-terminated name, which is the property the name was made NUL-terminated
 * for. So the entries pack back-to-back and the walker below steps over them.
 *
 * NESTED, AND NOT N MANIFEST TLVs, which is the other thing it could have been -- and the nesting
 * is what keeps a LISTING from being an ADVERTISEMENT. §3 has it that a manifest TLV *is* an
 * offer: a node that heard one adopts it. So answering "what manifests have you got" with manifest
 * TLVs would turn one question into a burst of offers at every node in earshot -- the exact burst
 * the advertise cadence refuses to make (one at a time, oldest first). Inside an INVENTORY value
 * those bytes are never dispatched as an offer, because the TLV's sub-kind is INVENTORY: the
 * offers table never sees them. A listing is a listing, an advertisement is an advertisement, and
 * the format is shared without the meaning being shared.
 *
 * WHICH ALSO MEANS A LISTING ENTRY IS A SNAPSHOT AND MUST NOT BE FED BACK TO AN OFFERS TABLE. Its
 * `expiry_m` is what was LEFT when the answer was built (§13's form), so 0 there means "expired,
 * and the next tick will drop it" -- not the revocation it would mean in an advertisement. The
 * nesting is what makes that re-use of the field safe; lifting an entry out and handing it to
 * whoever applies offers would undo it.
 *
 * NO `local` FLAG, and none is needed: §4 puts the originating station in an id's top twelve bits,
 * so "is this one yours or did you hear it" is `(id >> 12) == the station that sent the report`,
 * which is the same test the offers table applies to itself. A field for it would be a second copy
 * of something the id already says.
 * ----------------------------------------------------------------------- */

/* THE REQUEST'S SELECTION, which is a different byte string from the answer's header and is read
 * only here: `[scope:u8][id:u24]*`, verbatim the bytes a REQUEST carries after the subject. The
 * ids are a SET -- their order is whatever the asker typed and means nothing, a repeat means
 * nothing, and naming none of them means all of them.
 *
 * POSITIONAL, SO THE SCOPE BYTE TRAVELS EVEN WHEN IT IS ZERO if any id follows it: an id's meaning
 * is its offset, and dropping a leading zero slides every id one byte left.
 *
 * A ZERO ID NAMES NOTHING AND IS SKIPPED rather than refused, because 0 is this field's "unsaid"
 * in every medium that reaches it -- a console word, a JSON member, the args struct -- so a
 * selection of nothing but zeros is the unqualified question and not a question about nothing. It
 * cannot collide with a real object either (§4), which is what makes the skip safe to do silently.
 * A TRAILING PARTIAL ID goes the same way for a harder reason: two bytes are not an id, and a
 * value with no length field has nothing to resynchronise against.
 */
static inline uint8_t iotdata_content_inventory_select_count(const uint8_t *const sel, const size_t sellen) {
    uint8_t n = 0;
    for (size_t at = 1u; sel && at + 3u <= sellen; at += 3u)
        if (iotdata_node_entry_get_u24(sel, at) != (uint32_t)IOTDATA_CONTENT_INVENTORY_ALL)
            n++;
    return n;
}

/* Is this object one of the ones asked for? WALKED RATHER THAN COPIED into a table, which is what
   keeps this codec free of a maximum of its own: the selection's own length is the only bound, and
   asking the question once per gathered object over a handful of ids costs less than the array it
   would otherwise need on a device. A zero in the selection matches nothing, because no object has
   id 0. */
static inline bool iotdata_content_inventory_select_has(const uint8_t *const sel, const size_t sellen, const uint32_t id) {
    for (size_t at = 1u; sel && at + 3u <= sellen; at += 3u)
        if (iotdata_node_entry_get_u24(sel, at) == id)
            return true;
    return false;
}

/* What the ANSWER's header id must be for this selection -- the three readings at the top of this
   section, decided in ONE place so that a builder cannot pack a header saying one thing and then
   filter its entries by another. */
static inline uint32_t iotdata_content_inventory_select_header(const uint8_t *const sel, const size_t sellen) {
    const uint8_t n = iotdata_content_inventory_select_count(sel, sellen);
    if (n == 0u)
        return (uint32_t)IOTDATA_CONTENT_INVENTORY_ALL;
    if (n > 1u)
        return (uint32_t)IOTDATA_CONTENT_INVENTORY_SET;
    for (size_t at = 1u; at + 3u <= sellen; at += 3u) {
        const uint32_t id = iotdata_node_entry_get_u24(sel, at);
        if (id != (uint32_t)IOTDATA_CONTENT_INVENTORY_ALL)
            return id;
    }
    return (uint32_t)IOTDATA_CONTENT_INVENTORY_ALL; /* unreachable: a count of one found one above */
}

/* The scope byte, or ITEMS when nothing was selected, which is the unqualified question. The
   platform has a generic reader for every subject whose selection is a lone scope byte; this one
   exists because the library cannot see it, and because CONTENT's selection is the one that keeps
   going after that byte -- so the whole of its grammar belongs in one place. */
static inline uint8_t iotdata_content_inventory_select_scope(const uint8_t *const sel, const size_t sellen) {
    return (sel && sellen > 0u) ? sel[0] : (uint8_t)IOTDATA_NODE_CONTENT_SCOPE_ITEMS;
}

typedef struct {
    uint32_t id;      /* u24 */
    uint8_t state;    /* IOTDATA_CONTENT_STATE_*            */
    uint8_t flags;    /* IOTDATA_CONTENT_INVENTORY_FLAG_*    */
    uint32_t size;    /* u24 bytes the object IS; 0 = unknown */
    uint32_t held;    /* u24 bytes present                   */
    uint16_t since_s; /* since the last thing that moved     */
} iotdata_content_inventory_item_t;

/* One entry into `buf`. Returns the length written, or 0 -- a truncated entry is not a smaller
   entry, so it is refused rather than clipped, exactly as a manifest is. */
static inline size_t iotdata_content_inventory_item_encode(uint8_t *const buf, const size_t size, const iotdata_content_inventory_item_t *const e) {
    if (buf && e && size >= (size_t)IOTDATA_CONTENT_INVENTORY_ITEM_SIZE) {
        if (e->id <= (uint32_t)IOTDATA_CONTENT_ID_MAX && e->size <= (uint32_t)IOTDATA_CONTENT_SIZE_MAX && e->held <= (uint32_t)IOTDATA_CONTENT_SIZE_MAX) {
            iotdata_node_entry_put_u24(buf, 0, e->id);
            iotdata_node_entry_put_u8(buf, 3, e->state);
            iotdata_node_entry_put_u8(buf, 4, e->flags);
            iotdata_node_entry_put_u24(buf, 5, e->size);
            iotdata_node_entry_put_u24(buf, 8, e->held);
            iotdata_node_entry_put_u16(buf, 11, e->since_s);
            return (size_t)IOTDATA_CONTENT_INVENTORY_ITEM_SIZE;
        }
    }
    return 0;
}

/* Read item `index` back out of an ITEMS-scope value. The entries start after the shared header, so
   a reader walks `(vlen - 4) / 13` of them and a trailing remainder is ignored -- which keeps the
   weak extensibility positional packing gives: an entry WIDENED later is read by its own decoder
   and skipped cleanly by this one only if the width is agreed, so the width is a protocol constant
   and not a guess. */
static inline bool iotdata_content_inventory_item_decode(const uint8_t *const val, const size_t vlen, const uint8_t index, iotdata_content_inventory_item_t *const out) {
    const size_t at = (size_t)IOTDATA_CONTENT_HEADER_SIZE + (size_t)index * (size_t)IOTDATA_CONTENT_INVENTORY_ITEM_SIZE;
    if (val && out && at + (size_t)IOTDATA_CONTENT_INVENTORY_ITEM_SIZE <= vlen) {
        out->id = iotdata_node_entry_get_u24(val, at + 0);
        out->state = val[at + 3];
        out->flags = val[at + 4];
        out->size = iotdata_node_entry_get_u24(val, at + 5);
        out->held = iotdata_node_entry_get_u24(val, at + 8);
        out->since_s = iotdata_node_entry_get_u16(val, at + 11);
        return true;
    }
    return false;
}

/* How many items an ITEMS-scope value carries. THE LENGTH IS THE ONLY INPUT, which is what makes
   this the ITEMS arithmetic and nothing more general: a MANIFESTS value's entries are not a fixed
   width and its count cannot be divided out of a length at all. Hence the `_item_` in the name --
   handed a manifests value this would answer confidently and wrongly, and a reader switches on the
   header's tag before it chooses between this and _manifest_count() below. */
static inline uint8_t iotdata_content_inventory_item_count(const size_t vlen) {
    return (vlen > (size_t)IOTDATA_CONTENT_HEADER_SIZE) ? (uint8_t)((vlen - (size_t)IOTDATA_CONTENT_HEADER_SIZE) / (size_t)IOTDATA_CONTENT_INVENTORY_ITEM_SIZE) : 0u;
}

/* How many items fit in a value of `room` bytes -- what a builder asks before it starts. The
   manifests scope has no counterpart and needs none: its builder packs until a manifest does not
   fit and stops there, because a manifest is never truncated to fit in the first place. */
static inline uint8_t iotdata_content_inventory_item_capacity(const size_t room) {
    return iotdata_content_inventory_item_count(room);
}

/* Walk a MANIFESTS-scope value. `*cursor` is the caller's and starts at 0, which cannot collide
   with a real entry offset because the shared header occupies the first four bytes -- the same
   trick INVENTORY_ALL and SIG_NONE make of a value that was never available to mean anything else.
   It comes back as the offset of the NEXT entry.
 *
 * `out->name` POINTS INTO `val`, exactly as iotdata_content_manifest_decode() leaves it, so it is
 * valid only as long as the frame buffer is. Nothing is copied.
 *
 * AN ENTRY THAT DOES NOT PARSE ENDS THE WALK rather than being skipped. There is no per-entry
 * length to resynchronise on -- the terminator IS the length -- so a reader that could not find
 * this entry's end does not know where the next one starts, and guessing would read the tail of a
 * truncated listing as entries. A short page is the honest outcome, and PARTIAL already says
 * whether more was coming. */
static inline bool iotdata_content_inventory_manifest_next(const uint8_t *const val, const size_t vlen, size_t *const cursor, iotdata_content_manifest_t *const out) {
    if (val && cursor && out) {
        const size_t at = (*cursor == 0u) ? (size_t)IOTDATA_CONTENT_HEADER_SIZE : *cursor;
        if (at < vlen && iotdata_content_manifest_decode(&val[at], vlen - at, out)) {
            /* What that parse CONSUMED, which it does not return and which is derivable without a second
               scan: the fixed part, the name it just pointed us at, and the NUL that ended it. */
            *cursor = at + 21u + strlen(out->name) + 1u;
            return true;
        }
    }
    return false;
}

/* How many manifests a MANIFESTS-scope value carries -- by walking, because there is no other way
   to know (see above). A reader that is going to parse them anyway should just walk. */
static inline uint8_t iotdata_content_inventory_manifest_count(const uint8_t *const val, const size_t vlen) {
    size_t cursor = 0u;
    uint8_t n = 0;
    iotdata_content_manifest_t m;
    while (n < 0xFFu && iotdata_content_inventory_manifest_next(val, vlen, &cursor, &m))
        n++;
    return n;
}

static inline const char *iotdata_content_state_str(const uint8_t state) {
    switch (state) {
    case IOTDATA_CONTENT_STATE_HOLDING:
        return "holding";
    case IOTDATA_CONTENT_STATE_FETCHING:
        return "fetching";
    case IOTDATA_CONTENT_STATE_CACHING:
        return "caching";
    case IOTDATA_CONTENT_STATE_FAILED:
        return "failed";
    default:
        return "?";
    }
}

static inline const char *iotdata_node_content_scope_str(const uint8_t scope) {
    switch (scope) {
    case IOTDATA_NODE_CONTENT_SCOPE_ITEMS:
        return "items";
    case IOTDATA_NODE_CONTENT_SCOPE_MANIFESTS:
        return "manifests";
    default:
        return "?";
    }
}

/* THE SAME WORDS BACK THE OTHER WAY, so that what a person asks for and what comes back are spelled
   alike -- the property S1 was about. It lives beside _str() because the words belong to the TLV
   they scope, which is the rule iotdata_node_status.h states for the STATUS scope words.
 *
 * NOT A BITMASK, so no comma list: each scope is its own sub-kind with its own entry shape, and
 * "both" is two requests. "content" is accepted for "items" because that is what the question
 * sounds like out loud -- "what content have you got" -- while ITEMS is what the record is called,
 * the store's objects being the superset that includes the ones no manifest describes. */
static inline uint8_t iotdata_node_content_scope_from_name(const char *const s) {
    if (s && !strcmp(s, "manifests"))
        return (uint8_t)IOTDATA_NODE_CONTENT_SCOPE_MANIFESTS;
    return (uint8_t)IOTDATA_NODE_CONTENT_SCOPE_ITEMS; /* NULL, "items", "content": the unqualified question */
}

/* Whether a word is one of ours at all, which a positional parser needs and a lenient resolver
   cannot tell it: without this, `cont wobble` would quietly ask for the items scope. */
static inline bool iotdata_node_content_scope_is_valid(const char *const s) {
    return s && (!strcmp(s, "items") || !strcmp(s, "content") || !strcmp(s, "manifests"));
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
    if (!def)
        return 0;
    size_t slots = iotdata_node_variant_slots(def->num_pres_bytes);
    if (slots > IOTDATA_MAX_DATA_FIELDS)
        slots = IOTDATA_MAX_DATA_FIELDS;
    while (slots > 0 && iotdata_node_variant_field_id(def->fields[slots - 1u].type) == IOTDATA_NODE_VARIANT_FIELD_NONE)
        slots--;
    return slots;
}

/* Encode an IDS value: a big-endian u16 per stated presence slot, and nothing else. Returns the
   length, or 0 if it does not fit.

   NO VARIANT BYTE. It used to lead the value and the key now carries it -- which also means an
   IDS value is exactly an array of u16, so `vlen / 2` is the slot count and slot i is at 2i with
   no cursor and no off-by-one to get wrong. */
static inline size_t iotdata_node_variant_encode_ids(const iotdata_variant_def_t *const def, uint8_t *const buf, const size_t size) {
    if (!def || !buf)
        return 0;
    const size_t slots = iotdata_node_variant_stated_slots(def), need = slots * 2u;
    if (need > size || need > 0xFFu)
        return 0;
    for (size_t i = 0; i < slots; i++) {
        const uint16_t id = iotdata_node_variant_field_id(def->fields[i].type);
        buf[i * 2u] = (uint8_t)(id >> 8);
        buf[i * 2u + 1u] = (uint8_t)id;
    }
    return need;
}

/* What the labels from `slot` on take, terminators and all: whether a list fits where it is to go. */
static inline size_t iotdata_node_variant_labels_length(const iotdata_variant_def_t *const def, const size_t slot) {
    const size_t slots = iotdata_node_variant_stated_slots(def);
    size_t n = 0;
    for (size_t i = slot; i < slots; i++)
        n += (def->fields[i].label ? strlen(def->fields[i].label) : 0u) + 1u;
    return n;
}

/* Encode a LABELS value, or the next piece of one: one NUL-terminated name per stated slot, in slot
   order, from `*slot` on. As many as fit and each of them whole, and `*slot` is left at the first
   that did not, which is iotdata_node_variant_stated_slots() once the list is complete. Returns the
   length, or 0 if not even the next label fits.

   THIS IS THE ONE VALUE THAT CAN OVERFLOW A FRAME BY ITSELF (27 slots against a 246-byte value),
   and `slot` is the caller's so that it cannot be overlooked: what is left is owed, in the next
   frame and under the same key. See the LABELS note in the key block above. */
static inline size_t iotdata_node_variant_encode_labels(const iotdata_variant_def_t *const def, size_t *const slot, uint8_t *const buf, const size_t size) {
    if (!def || !slot || !buf)
        return 0;
    const size_t cap = (size < 0xFFu) ? size : 0xFFu, slots = iotdata_node_variant_stated_slots(def);
    size_t n = 0;
    for (; *slot < slots; (*slot)++) {
        const char *const f = def->fields[*slot].label ? def->fields[*slot].label : "";
        const size_t l = strlen(f) + 1u;
        if (n + l > cap)
            break; /* the next piece starts here */
        memcpy(&buf[n], f, l);
        n += l;
    }
    return n;
}

/* Encode a NAME value: the variant's own name, NUL-terminated so a decoder can use it in place.
   Returns the length, or 0 if it does not fit. A variant with no name of its own encodes as the
   empty string rather than as an absent key: "I have no name for it" is an answer, and the key
   having been asked for is the question. */
static inline size_t iotdata_node_variant_encode_name(const iotdata_variant_def_t *const def, uint8_t *const buf, const size_t size) {
    if (!def || !buf || size < 1u)
        return 0;
    const char *const vname = def->name ? def->name : "";
    const size_t l = strlen(vname), need = l + 1u;
    if (need > size || need > 0xFFu)
        return 0;
    memcpy(buf, vname, l);
    buf[l] = '\0';
    return need;
}

/* How many slots an IDS value states. An odd length cannot be an array of u16 and reads as 0. */
static inline size_t iotdata_node_variant_ids_count(const uint8_t *const v, const size_t vlen) {
    if (!v || (vlen % 2u))
        return 0;
    return vlen / 2u;
}

/* The field in one slot of an IDS value. Past the end is NONE, which is what makes trimming safe. */
static inline uint16_t iotdata_node_variant_field_at(const uint8_t *const v, const size_t vlen, const size_t slot) {
    if (slot >= iotdata_node_variant_ids_count(v, vlen))
        return IOTDATA_NODE_VARIANT_FIELD_NONE;
    return (uint16_t)(((uint16_t)v[slot * 2u] << 8) | v[slot * 2u + 1u]);
}

/* A name out of a LABELS or a NAME value: index i is the i'th string in it, so for LABELS that is
   slot i -- counted from the first slot of the piece, where the list came in pieces -- and for NAME
   only index 0 exists. Returns NULL when that string is not in this value. The result points into
   the value and is NUL-terminated there.

   INDEX 0 IS NOW THE FIRST SLOT AND NOT THE VARIANT'S OWN NAME, because the variant's name moved
   to a key of its own -- so the +1 every caller used to carry is gone. A caller that still skips
   one would silently read slot 1's label as slot 0's, which no compiler can catch, so both callers
   were changed with this function rather than after it. */
static inline const char *iotdata_node_variant_name_at(const uint8_t *const v, const size_t vlen, const size_t index) {
    if (!v)
        return NULL;
    size_t at = 0;
    for (size_t i = 0;; i++) {
        if (at >= vlen)
            break;
        const size_t start = at;
        while (at < vlen && v[at] != 0u)
            at++;
        if (at >= vlen)
            break; /* unterminated: malformed rather than read past */
        at++;
        if (i == index)
            return (const char *)&v[start];
    }
    return NULL;
}

#endif /* IOTDATA_NODE_H */
