/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * include/fix/c_api/dict.h — C-ABI dictionary loader (052 US1 / FR-001..003)
 *
 * [2i §3.10 / §4.2.1] commitment: expose fixpp_dict_t create/destroy so a pure-C
 * or Python consumer can construct the dictionary handle that
 * fixpp_session_config_set_dictionary requires.  Implements the L-050-1 seam
 * replacement — the "make the seam real" goal of 052.
 *
 * 099-fixt-appl-version-validation: also the constants fixpp_msg_version's bytes take.
 *
 * C-clean: no C++ symbols, no C++ syntax.  Compiles as C11.
 */

#ifndef FIXPP_C_API_DICT_H
#define FIXPP_C_API_DICT_H

#include <fix/c_api/error.h>
#include <fix/c_api/export.h>
#include <fix/c_api/handles.h>

/* ── The bytes of fixpp_resolved_msg_version_t ([2i §3.10]; message.h) ──────
 *
 * The values of dict::application_version, dict::session_version and
 * dict::resolved_message_version::kind. They are not wire values, which do not
 * coincide with them: 1137=9 is FIXPP_APPL_VER_FIX50SP2. No mapping call is added:
 * a caller that wants the wire value reads the field with fixpp_msg_get_string.
 *
 * NOLINTBEGIN(cppcoreguidelines-macro-usage,cppcoreguidelines-macro-to-enum,
 *             modernize-macro-to-enum) */
#define FIXPP_APPL_VER_UNKNOWN 0
#define FIXPP_APPL_VER_FIX40 1
#define FIXPP_APPL_VER_FIX41 2
#define FIXPP_APPL_VER_FIX42 3
#define FIXPP_APPL_VER_FIX43 4
#define FIXPP_APPL_VER_FIX44 5
#define FIXPP_APPL_VER_FIX50 6
#define FIXPP_APPL_VER_FIX50SP1 7
#define FIXPP_APPL_VER_FIX50SP2 8
#define FIXPP_APPL_VER_FIXLATEST 9

#define FIXPP_SESSION_VER_UNKNOWN 0
#define FIXPP_SESSION_VER_FIX40 1
#define FIXPP_SESSION_VER_FIX41 2
#define FIXPP_SESSION_VER_FIX42 3
#define FIXPP_SESSION_VER_FIX43 4
#define FIXPP_SESSION_VER_FIX44 5
#define FIXPP_SESSION_VER_FIX50 6
#define FIXPP_SESSION_VER_FIX50SP1 7
#define FIXPP_SESSION_VER_FIX50SP2 8
#define FIXPP_SESSION_VER_FIXT11 9
#define FIXPP_SESSION_VER_FIXLATEST 10

#define FIXPP_MSG_KIND_SESSION_ADMIN 0
#define FIXPP_MSG_KIND_APPLICATION 1
/* NOLINTEND(cppcoreguidelines-macro-usage,cppcoreguidelines-macro-to-enum,
             modernize-macro-to-enum) */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * fixpp_dict_load_from_xml — load a FIX XML data dictionary from a filesystem path.
 *
 * Wraps fixpp::dict::load_any(path, std::pmr::new_delete_resource()) and
 * produces an OWNING fixpp_dict_t (refcounted shared_ptr<const Dictionary>).  A
 * host's std::pmr::set_default_resource() does not affect the dictionary's
 * storage. BREAKING (C-ABI 1.8): it used to allocate from the default resource
 * installed at load time.  Pass
 * the result to fixpp_session_config_set_dictionary (which copies the shared_ptr),
 * then call fixpp_dict_destroy on your handle.
 *
 * BREAKING (C-ABI 1.9): a Length+Data pair a loaded dictionary declares only
 * inside a component or group is now a dictionary pair; the other 1.9 notes
 * about such a pair follow from it (FR-020 and FR-021 are separate causes). The
 * return code is the same, but the dictionary this call yields carries the pair.
 *
 * BREAKING (C-ABI 1.16, [const §X.7]; 102-dict-width-multichar-type, fixpp#654): an
 * Orchestra document whose component, group, componentRef or groupRef ids pass 65535,
 * up to 2147483647, now returns FIXPP_ERR_OK where it returned
 * FIXPP_ERR_CAPI_CONFIG_INVALID; an id above 2147483647 is still refused. The return
 * code is the same, but the dictionary this call yields is corrected for a base of more
 * than 65,535 components, whose component identities and message expansions through a
 * componentRef past that point are now their own, and for a base whose group side table
 * passes UINT16_MAX entries, whose groups' members are now their own. The calls that read
 * such a dictionary carry C-ABI 1.16 paragraphs in message.h and session.h.
 *
 * BREAKING (C-ABI 1.20, [const §X.7]; W2, fixpp#665, #686): a custom dictionary this
 * call loaded is now refused with FIXPP_ERR_CAPI_CONFIG_INVALID when it defines one
 * count tag differently at one key, in delimiter, member set or required set (in the
 * body and the trailer of one message, in the header and the trailer, or as an
 * Orchestra group referenced at one key with two presence values that give two
 * required sets), and when a nested group's delimiter equals that of any group
 * enclosing it in any occurrence, a grandparent or further included. A custom
 * dictionary it refused now returns FIXPP_ERR_OK when only the former first-seen
 * delimiter check refused it (a parent's and a child's delimiter taken from different
 * occurrences), or when the former completeness check refused it although each of its
 * count tags has a capture in its message.
 *
 * BREAKING (C-ABI 1.22, [const §X.7]; fixpp#650, #676, #677, #763): this call now
 * returns FIXPP_ERR_CAPI_CONFIG_INVALID for a dictionary
 *  - in which a component reaches itself through its references, or an Orchestra group
 *    does that a message or a component reaches: the call overflowed the stack. An
 *    Orchestra group that neither reaches is never expanded, and still loads;
 *  - whose references expand past a fixed limit, in the number of steps or in depth: it
 *    returned FIXPP_ERR_OK, or used up the stack or the memory. Both limits are set from
 *    the dictionaries fixpp ships, all of which load, and neither is configurable;
 *  - whose names and code texts, or whose codes, pass what a 32-bit offset can address:
 *    it returned FIXPP_ERR_OK and a dictionary that could answer with wrong names;
 *  - in which, in a message, the header or the trailer, a nested group holds, as any
 *    direct member, the delimiter of a group that encloses it: it returned
 *    FIXPP_ERR_OK, and a read split the enclosing group's
 *    instances wrongly. 1.20 refused this only when the member was the nested group's own
 *    delimiter. A member the two groups share that is not the enclosing group's delimiter
 *    still loads.
 * There is still no separate limit on the file's size, element depth or number of
 * entries: the caller chooses the file.
 *
 * THUNK: construction-time — catches all exceptions thrown by XmlLoader
 * (xml_parse_error / unknown_version_error / xml_oom_error on bad or missing
 * input) and maps them to FIXPP_ERR_CAPI_CONFIG_INVALID; no exception escapes
 * across extern "C".
 *
 * Reentrancy: single-thread.
 *
 * @return FIXPP_ERR_OK on success (*out_dict is non-null and owning).
 *         FIXPP_ERR_NULL_HANDLE if path or out_dict is NULL.
 *         FIXPP_ERR_CAPI_CONFIG_INVALID if the file is missing, unreadable, not
 *         well-formed XML, not a recognised FIX dictionary version, or refused for a
 *         reason a BREAKING note above names (*out_dict is set to NULL on this path).
 *         *out_dict is NULL on every failure path (FR-003).
 */
FIXPP_API_EXPORT fixpp_error_t fixpp_dict_load_from_xml(const char*     path,
                                                         fixpp_dict_t** out_dict);

/** fixpp_dict_load_from_xml_with_overlay — load a base dictionary with one dialect overlay.
 *
 *  Wraps `fixpp::dict::load_any_with_overlay(base_path, overlay_path,
 *  std::pmr::new_delete_resource())`. The overlay is in the base's format (QuickFIX XML or FIX
 *  Orchestra).
 *
 *  THUNK: construction-time; never on a hot path.
 *  Reentrancy: single-thread.
 *
 *  Returns a code only: fixpp_strerror gives the code's fixed text. The conflicting element or
 *  the cap is named in the C++ exception, not here. Unlike fixpp_dict_load_from_xml, which maps
 *  every failure to FIXPP_ERR_CAPI_CONFIG_INVALID, this function returns the DICT codes below.
 *
 *  BREAKING (C-ABI 1.16, [const §X.7]; 102-dict-width-multichar-type, fixpp#654): an overlay
 *  whose only refusal was a component or group side table that would stop fitting 16 bits now
 *  returns FIXPP_ERR_OK where it returned FIXPP_ERR_DICT_LIMIT_EXCEEDED; with that fault and a
 *  fault the guard detects after it (a conflict, a load or build failure after the splice, an
 *  allocation failure) it returns that fault's code, FIXPP_ERR_DICT_CONFIG or
 *  FIXPP_ERR_DICT_OOM, where it returned FIXPP_ERR_DICT_LIMIT_EXCEEDED. An Orchestra base or
 *  overlay whose only refusal was a component, group, componentRef or groupRef id in
 *  65536..2147483647 now returns FIXPP_ERR_OK where it returned FIXPP_ERR_DICT_CONFIG. Such an
 *  input whose refusal was a guard the skipped id moved now returns the expansion budget's
 *  FIXPP_ERR_DICT_LIMIT_EXCEEDED where it returned FIXPP_ERR_DICT_CONFIG; where the
 *  new-definition cap counted an overlay's restatement of such a base definition as new
 *  (FIXPP_ERR_DICT_LIMIT_EXCEEDED), the restatement now matches and the load goes on to the
 *  later guards. The return code is the same, but the dictionary this call yields is corrected
 *  as fixpp_dict_load_from_xml's C-ABI 1.16 note states, for a base past 65,535 components or
 *  a group side table past UINT16_MAX entries.
 *
 *  BREAKING (C-ABI 1.20, [const §X.7]; W2, fixpp#665, #686): a custom base or overlay
 *  this call loaded is now refused with FIXPP_ERR_DICT_CONFIG for the definition clash
 *  and the enclosing-delimiter collision fixpp_dict_load_from_xml's C-ABI 1.20 note
 *  names, and one it refused with FIXPP_ERR_DICT_CONFIG for the two checks that note
 *  names as removed or narrowed now returns FIXPP_ERR_OK, or the code of a later check.
 *
 *  BREAKING (C-ABI 1.22, [const §X.7]; fixpp#650, #676, #677, #763): what
 *  fixpp_dict_load_from_xml's C-ABI 1.22 note names is refused here too. A base past either
 *  limit by itself returns FIXPP_ERR_DICT_CONFIG. Its number of steps is tested before the
 *  overlay's own budget, so an overlay past that budget over such a base returns
 *  FIXPP_ERR_DICT_CONFIG, also where it returned FIXPP_ERR_DICT_LIMIT_EXCEEDED before; its depth
 *  is tested after that budget. An overlay that makes the expansion pass the depth limit
 *  returns FIXPP_ERR_DICT_LIMIT_EXCEEDED, and the budget for what an overlay adds now also
 *  holds, by itself, for what it adds to a QuickFIX XML header and trailer, whether or not
 *  the base has a message. Names or codes past a 32-bit offset, and, in a message, the header
 *  or the trailer, a nested group that holds an enclosing group's delimiter, return
 *  FIXPP_ERR_DICT_CONFIG whichever document brings them. A cycle keeps its code,
 *  FIXPP_ERR_DICT_CONFIG.
 *
 *  @return FIXPP_ERR_OK                   *out_dict owns a new handle (destroy with
 *                                         fixpp_dict_destroy)
 *  @return FIXPP_ERR_NULL_HANDLE          base_path, overlay_path or out_dict is NULL;
 *                                         *out_dict = NULL when out_dict is not NULL
 *  @return FIXPP_ERR_DICT_LIMIT_EXCEEDED  the load threw fixpp::dict::overlay_limit_error (its
 *                                         causes are listed once, in xml_loader.hpp);
 *                                         *out_dict = NULL
 *  @return FIXPP_ERR_DICT_OOM             allocation failed anywhere in the call, including the
 *                                         handle's own allocation; *out_dict = NULL
 *  @return FIXPP_ERR_DICT_CONFIG          any other load or merge failure, an empty or unreadable
 *                                         path included; *out_dict = NULL
 */
FIXPP_API_EXPORT fixpp_error_t fixpp_dict_load_from_xml_with_overlay(
    const char* base_path, const char* overlay_path, fixpp_dict_t** out_dict);

/**
 * fixpp_dict_destroy — release the consumer's reference to a dictionary handle.
 *
 * NULL-safe (NULL input → no-op).  Never throws.  Owning/refcounted: releases
 * ONE shared_ptr reference; the underlying Dictionary persists while any session
 * still holds a reference to it.
 *
 * Idempotent double-destroy-safe via a tombstone ([2i §4.2.1]): checks tag_,
 * rewrites it to FIXPP_HANDLE_TAG_DEAD, and retains a dead shell (never freed)
 * so a second same-pointer destroy is a safe no-op (no double-free, no UAF).
 * Shell growth is O(load/destroy cycle count), NOT O(live handles) — load once
 * and reuse the handle where call frequency matters (see L-052-4).
 *
 * The full destroy critical section {tag_ check, shared_ptr release,
 * tag_=DEAD, dead-shell insert} runs under ONE process-global mutex so that
 * concurrent same-pointer destroys from two threads are serialised (FR-002).
 *
 * Reentrancy: thread-safe.
 */
FIXPP_API_EXPORT void fixpp_dict_destroy(fixpp_dict_t* dict);

#ifdef __cplusplus
}
#endif

#endif /* FIXPP_C_API_DICT_H */
