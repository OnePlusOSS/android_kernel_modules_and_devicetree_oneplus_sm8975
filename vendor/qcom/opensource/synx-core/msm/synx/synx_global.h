/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#ifndef __SYNX_SHARED_MEM_H__
#define __SYNX_SHARED_MEM_H__

#include "synx_err.h"
#include "ipclite_client.h"
#include "synx_internal.h"

#include <synx_header.h>


/* synx handle encoding */
#define SYNX_HANDLE_INDEX_BITS         16
#define SYNX_HANDLE_CORE_BITS          4
#define SYNX_HANDLE_GLOBAL_FLAG_BIT    1
#define SYNX_HANDLE_REUSABLE_BIT       22

#define IS_REUSABLE_FENCE(handle)      ((handle >> SYNX_HANDLE_REUSABLE_BIT) & 1)

#define SYNX_GLOBAL_SHARED_LOCKS       1
#define SYNX_GLOBAL_MAX_OBJS           4096
#define SYNX_GLOBAL_MAX_PARENTS        4

#define SYNX_HANDLE_INDEX_MASK         ((1UL<<SYNX_HANDLE_INDEX_BITS)-1)

#define SHRD_MEM_DUMP_NUM_BMAP_WORDS   10
#define NUM_CHAR_BIT                   8

/* spin lock timeout (ms) */
#define SYNX_HWSPIN_TIMEOUT            500
#define SYNX_HWSPIN_ID                 10

/**
 * enum synx_gmem_lock_caller - Identifies which function acquired the gmem lock.
 * Used in lock_info[] for debug purposes.
 */
enum synx_gmem_lock_caller {
	SYNX_GMEM_CALLER_NONE                        = 0,
	SYNX_GMEM_CALLER_FETCH_HANDLE_DETAILS        = 1,
	SYNX_GMEM_CALLER_DUMP_BITMAP                 = 2,
	SYNX_GMEM_CALLER_DUMP_TABLE                  = 3,
	SYNX_GMEM_CALLER_INIT_COREDATA               = 4,
	SYNX_GMEM_CALLER_GET_WAITING_CORES           = 5,
	SYNX_GMEM_CALLER_SET_WAITING_CORE            = 6,
	SYNX_GMEM_CALLER_GET_SUBSCRIBED_CORES        = 7,
	SYNX_GMEM_CALLER_FETCH_HANDLE                = 8,
	SYNX_GMEM_CALLER_SET_SUBSCRIBED_CORE         = 9,
	SYNX_GMEM_CALLER_CLEAR_SUBSCRIBED_CORE       = 10,
	SYNX_GMEM_CALLER_GET_PARENTS_NUM             = 11,
	SYNX_GMEM_CALLER_GET_PARENTS                 = 12,
	SYNX_GMEM_CALLER_GET_STATUS                  = 13,
	SYNX_GMEM_CALLER_GET_STATUS_CHECK_WAITER     = 14,
	SYNX_GMEM_CALLER_TEST_STATUS_SET_WAIT        = 15,
	SYNX_GMEM_CALLER_TEST_STATUS_SET_PARENT_WAIT = 16,
	SYNX_GMEM_CALLER_UPDATE_STATUS_CORE          = 17,
	SYNX_GMEM_CALLER_UPDATE_STATUS               = 18,
	SYNX_GMEM_CALLER_GET_REF                     = 19,
	SYNX_GMEM_CALLER_PUT_REF                     = 20,
	SYNX_GMEM_CALLER_MERGE_PARENT_INIT           = 21,
	SYNX_GMEM_CALLER_MERGE_CHILD                 = 22,
	SYNX_GMEM_CALLER_MERGE_PARENT_FINALIZE       = 23,
	SYNX_GMEM_CALLER_MERGE_FAIL_CLEANUP          = 24,
	SYNX_GMEM_CALLER_RECOVER_INTEROP             = 25,
	SYNX_GMEM_CALLER_TEST_STATUS_UPDATE_COREDATA = 26,
	SYNX_GMEM_CALLER_RECOVER_INDEX               = 27,
	SYNX_GMEM_CALLER_SET_SECURITY_KEY            = 28,
};

/* internal signal states */
#define SYNX_STATE_INVALID             0
#define SYNX_STATE_ACTIVE              1
#define SYNX_STATE_SIGNALED_ERROR      3
#define SYNX_STATE_SIGNALED_EXTERNAL   5
#define SYNX_STATE_SIGNALED_SSR        6
#define SYNX_STATE_TIMEOUT             7

/* dma fence states */
#define SYNX_DMA_FENCE_STATE_MAX             4096

/**
 * struct synx_global_coredata - Synx global object, used for book keeping
 * of all metadata associated with each individual global entry
 *
 * @status       : Synx signaling status
 * @handle       : Handle of global entry
 * @refcount     : References owned by each core
 * @num_child    : Count of children pending signal (for composite handle)
 * @subscribers  : Cores owning reference on this object
 * @waiters      : Cores waiting for notification
 * @parents      : Composite global coredata index of parent entities
 *                 Can be part of SYNX_GLOBAL_MAX_PARENTS composite entries.
 * @h_hwfence    : Handle used for inter-operability with the hw-fence framework.
 * @reserved     : Reserved
 * @security_key : 64 bit key passed by client to be used for authentication.
 * @client_data  : 64-bit client_data associated with the handle
 */
#if IS_ENABLED(CONFIG_EXTENSIBLE_GLCOREDATA)
struct synx_global_coredata {
	u32 status;
	u32 handle;
	u16 refcount;
	u16 num_child;
	u16 subscribers;
	u16 waiters;
	u16 parents[SYNX_GLOBAL_MAX_PARENTS];
	u32 h_hwfence;
	u32 reserved;
	u64 security_key;
	u64 client_data;
};
#else
struct synx_global_coredata {
	u32 status;
	u32 handle;
	u16 refcount;
	u16 num_child;
	u16 subscribers;
	u16 waiters;
	u16 parents[SYNX_GLOBAL_MAX_PARENTS];
	u32 h_hwfence;
};
#endif

/**
 * struct synx_shared_mem - Synx global shared memory descriptor
 *
 * @bitmap : Bitmap for allocating entries form table
 * @locks  : Array of locks for exclusive access to table entries
 * @table  : Array of Synx global entries
 */
struct synx_shared_mem {
	u32 *bitmap;
	u32 *locks;
	struct synx_global_coredata *table;
};

// Forward declaring this structure which will be found in synx_interop.h
struct synx_hwfence_interops;

/**
 * synx_is_valid_idx - Check if index is valid
 *
 * @param idx : Index to validate
 *
 * @return true if valid, false otherwise
 */
static inline bool synx_is_valid_idx(u32 idx)
{
	if (idx != 0 && idx < SYNX_GLOBAL_MAX_OBJS)
		return true;
	return false;
}

/**
 * synx_gmem_init - Request hw_spinlock if required and memset starting
 *                  index of global memory
 *
 * @return Zero on success, negative error on failure.
 */
int synx_gmem_init(void);

/**
 * synx_global_mem_init - Initialize global shared memory
 *
 * @return Zero on success, negative error on failure.
 */
int synx_global_mem_init(void);

/**
 * synx_global_free_synx_hwlock - Free Synx HW lock
 *
 * @return Zero on success, negative error on failure.
 */
int synx_global_free_synx_hwlock(void);

/**
 * synx_global_map_core_id - Map Synx core ID to IPC Lite host
 *
 * @param id : Core Id to map
 *
 * @return IPC host ID.
 */
u32 synx_global_map_core_id(enum synx_core_id id);

/**
 * synx_global_memrory_is_empty - Check if global memory is empty
 *
 * @return SYNX_SUCCESS if empty, error otherwise.
 */
int synx_global_memory_is_empty(void);

/**
 * synx_global_alloc_index - Allocate new global entry
 *
 * @param idx : Pointer to global table index (filled by function)
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_alloc_index(u32 *idx);

/**
 * synx_global_set_security_key - Set existing security key if not present
 *
 * @param h_synx : Synx global handle
 * @param security_key : 64 bit security key passed by clients
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
#if IS_ENABLED(CONFIG_EXTENSIBLE_GLCOREDATA)
int synx_global_set_security_key(u32 h_synx, u64 security_key);
#endif

/**
 * synx_global_init_coredata - Allocate new global entry
 *
 * @param h_synx : Synx global handle
 * @param security_key : 64 bit security key passed by clients
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_init_coredata(u32 h_synx, u64 security_key);

/**
 * synx_global_get_waiting_cores - Get list of all the waiting core on global entry
 *
 * Will fill the cores array with TRUE if core is waiting, and
 * false if not. Indexed through enum synx_core_id.
 *
 * @param idx   : Global entry index
 * @param cores : Array of boolean variables, one each for supported core.
 *                Array should contain SYNX_CORE_MAX entries.
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_get_waiting_cores(u32 idx, bool *cores);

/**
 * synx_global_set_waiting_core - Set core as a waiting core on global entry
 *
 * @param idx : Global entry index
 * @param id  : Core to be set as waiter
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_set_waiting_core(u32 idx, enum synx_core_id id);

/**
 * synx_global_get_subscribed_cores - Get list of all the subscribed core on global entry
 *
 * Will fill the cores array with TRUE if core is subscribed, and
 * false if not. Indexed through enum synx_core_id.
 *
 * @param idx   : Global entry index
 * @param cores : Array of boolean variables, one each for supported core.
 *                Array should contain SYNX_CORE_MAX entries.
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_get_subscribed_cores(u32 idx, bool *cores);

/**
 * synx_global_set_subscribed_core - Set core as a subscriber core on global entry
 *
 * @param idx : Global entry index
 * @param id  : Core to be added as subscriber
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_set_subscribed_core(u32 idx, enum synx_core_id id);

/**
 * synx_global_clear_subscribed_core - Clear core as a subscriber core on global entry
 *
 * @param idx : Global entry index
 * @param id  : Core to be added as subscriber
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_clear_subscribed_core(u32 idx, enum synx_core_id id);

/**
 * synx_global_get_status - Get status of the global entry
 *
 * @param idx : Global entry index
 *
 * @return Global entry status
 */
u32 synx_global_get_status(u32 idx);

/**
 * synx_global_get_status_and_check_waiter - Get status of global entry and
 * check if the given core is registered as a waiter
 *
 * @param idx       : Global entry index
 * @param id        : Core ID to check waiter status for
 * @param status    : Status of the global entry (filled by function)
 * @param is_waiter : Set to true if the given core is a registered waiter
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_get_status_and_check_waiter(u32 idx,
	enum synx_core_id id, u32 *status, bool *is_waiter);

/**
 * synx_global_test_status_set_wait - Check status and add core as waiter if not signaled
 *
 * This tests and adds the waiter in one atomic operation, to avoid
 * race with signal which can miss sending the IPC signal if
 * check status and set as done as two different operations
 * (signal coming in between the two ops).
 *
 * @param idx : Global entry index
 * @param id  : Core to be set as waiter (if unsignaled)
 *
 * @return Status of global entry idx.
 */
u32 synx_global_test_status_set_wait(u32 idx,
	enum synx_core_id id);

/**
 * synx_global_test_status_set_parent_child_wait - Check status and add core as waiter
 * for child or parent
 *
 * @param idx : Global entry index
 * @param id  : Core to be set as waiter (if unsignaled)
 *
 * @return Status of global entry idx.
 */
int synx_global_test_status_set_parent_child_wait(u32 idx,
	enum synx_core_id id);

/**
 * synx_global_update_status - Update status of the global entry
 *
 * Function also updates the parent composite handles
 * about the signaling.
 *
 * @param idx    : Global entry index
 * @param status : Signaling status
 * @param client_data : 64-bit client_data provided with the signal.
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_update_status(u32 idx, u32 status, u64 client_data);

/**
 * synx_global_update_status_core - Update status of the global entry
 *
 * @param idx          : Global entry index
 * @param status       : status of handle
 * @param is_recursion : false if called from a different function;
 *                       accordingly rejects signals on parent handle.
 * @param client_data  : 64-bit client_data provided with the signal.
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */

int synx_global_update_status_core(u32 idx, u32 status, bool is_recursion, u64 client_data);

/**
 * synx_global_get_clientdata - Get client data information for particular global entry
 *
 * @param idx        : Global entry index
 * @param clientdata : Reference to fetch client data for global entry
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_get_clientdata(u32 idx, u64 *clientdata);

/**
 * synx_global_get_ref - Get additional reference on global entry
 *
 * @param idx : Global entry index
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_get_ref(u32 idx);

/**
 * synx_global_put_ref - Release reference on global entry
 *
 * @param idx : Global entry index
 */
void synx_global_put_ref(u32 idx);

/**
 * synx_global_get_parents - Get the global entry index of all composite parents
 *
 * @param idx     : Global entry index whose parents are requested
 * @param parents : Array of global entry index of composite handles
 *                  Filled by the function. Array should contain atleast
 *                  SYNX_GLOBAL_MAX_PARENTS entries.
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_get_parents(u32 idx, u32 *parents);

/**
 * synx_global_merge - Merge handles to form global handle
 *
 * Is essential for merge functionality.
 *
 * @param idx_list : List of global indexes to merge
 * @param num_list : Number of handles in the list to merge
 * @params p_idx   : Global entry index allocated for composite handle
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_merge(u32 *idx_list, u32 num_list, u32 p_idx);

/**
 * synx_global_recover - Recover handles subscribed by specific core
 *
 * @param id : Core ID to clean up
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_recover(enum synx_core_id id);

/**
 * synx_global_clean_cdsp_mem - Release handles created/used by CDSP
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_clean_cdsp_mem(void);

/**
 * synx_global_dump_shared_memory - Prints the top entries of
 * bitmap and table in global shared memory.
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */

int synx_global_dump_shared_memory(void);

/**
 * synx_global_fetch_handle_details - Fetches the synx handle from
 * global shared memory.
 *
 * @param idx :  Global entry index whose handle is requested.
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_fetch_handle_details(u32 idx, u32 *h_synx);

/**
 * synx_global_test_status_update_coredata - Check status and if handle is not
 * signaled then take reference on global entry, add core as waiter and
 * subscriber, add hwfence mapping
 *
 * This tests and adds the waiter and hwfence in one atomic operation, to avoid
 * race with signal which can miss sending the IPC signal or mismatch in synx
 * to hw fence entries if these operations are done separately
 * (signal coming in between the two ops).
 *
 * @param idx               : Global entry index
 * @param id                : Core to be set as waiter and subscriber (if unsignaled)
 * @param h_hwfence         : hw_fence handle to be mapped.
 * @param is_waiter         : Flag to set core as waiter.
 * @param skip_soccp_signal : If true, skips standard fence handling
 *                            (used with SYNX_IMPORT_SKIP_SOCCP_SIGNAL)
 *
 * @return Status of global entry idx.
 */
int synx_global_test_status_update_coredata(u32 idx,
	enum synx_core_id id, u32 h_hwfence,
	bool is_waiter, bool skip_soccp_signal);


/* Function to fetch global shared memory entry */
bool synx_fetch_global_shared_memory_handle_details(u32 synx_handle,
	struct synx_global_coredata *synx_global_entry);

/**
 * synx_global_recover_index - Recover handle subscribed by specific core
 *
 * In case of any hw-fence client SSR, the core_id will be SOCCP.
 *
 * @param core_id       : Crashed core id
 * @param global_unlock : Check if global hw lock has to be unlocked
 * @param idx           : Global entry index
 * @param status        : Signaling status
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_recover_index(enum synx_core_id core_id, bool global_unlock,
	u32 idx, u32 status);

/**
 * synx_global_recover_interop - Recover handles subscribed by specific core
 *
 * In case of synx producer fences, synx_hwfence_signal_fence has to be called
 * to notify hwfence consumer about SSR status.
 *
 * @param core_id            : Crashed core id
 * @param hwfence_shared_ops : Internal ops used by hw-fence and synx drivers
 *
 * @return SYNX_SUCCESS on success. Negative error on failure.
 */
int synx_global_recover_interop(enum synx_core_id core_id,
	struct synx_hwfence_interops *hwfence_shared_ops);

u32 synx_global_get_parents_num(u32 idx);
#endif /* __SYNX_SHARED_MEM_H__ */
