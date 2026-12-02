NUMA-Aware PER-CPU Framework
============================

.. contents::
   :local:
   :depth: 2

Introduction
============

Modern System designs increasingly adopt multi-node architectures, where the
system is divided into multiple topological units such as chiplet, socket, or
any other isolated unit of compute and memory. Each node typically has its own
local memory, and CPUs within a node can access this memory with lower latency
compared to memory located on remote nodes. In TF-A's current implementation,
per-cpu data (such as PSCI context, SPM context, etc.) is stored in a global
array or contiguous region, usually located in the memory of a single node. This
approach introduces two key issues in multi-node systems:

- **Storage Constraints:** As systems scale to include more CPUs and nodes, this
  centralized allocation becomes a bottleneck.  The memory capacity of a single
  node may be insufficient to hold per-cpu data for all CPUs. This constraint
  limits scalability in systems where each node has limited local memory.

  .. figure:: ../resources/diagrams/per_cpu_numa_numa_disabled.png
     :alt: Storage Problem in Multi-node Systems
     :align: right
     :width: 500px

  *Figure: Typical BL31 binary storage in local memory*

- **Non-Uniform Memory Access (NUMA) Latency:** In multi-node systems, memory
  access across nodes incurs additional latency due to interconnect traversal.
  When per-cpu data is centralized on a single node, CPUs on remote nodes must
  access their per-cpu data via the interconnect, leading to increased latency
  for frequent operations like context switching, exception handling, and crash
  reporting. This violates NUMA design principles, where data locality is
  critical to achieving performance and scalability.

To address these challenges, the NUMA-Aware per-cpu framework has been
introduced. This framework optimizes the allocation and access of per-cpu
objects by allowing platforms to place them in nodes with least access latency.

Design
======

To address these architectural challenges, TF-A introduces the NUMA-aware per
cpu framework. This framework is designed to give platforms the opportunity to
allocate per-cpu data as close to the calling CPU as possible, ideally within
the same NUMA node, thereby reducing access latency and improving overall memory
scalability.

The framework provides standardized interfaces and mechanisms for
**allocating**, **defining**, and **accessing** per-cpu data in a NUMA-aware
environment. This ensures portability and maintainability across different
platforms while optimizing for performance in multi-node systems.

.per_cpu Section
----------------

A dedicated .per_cpu section to **allocate** per-cpu global variables, ensuring
that these objects are allocated in the local memory of each NUMA node. Figure
illustrates how per-cpu objects are allocated in the local memory of their
respective nodes. The necessary linker modifications to support this layout are
shown in the accompanying snippet.

.. figure:: ../resources/diagrams/per_cpu_numa_numa_enabled.png
   :alt: NUMA-Aware PER-CPU Framework Overview
   :align: center
   :width: 2000px

*Figure: BL31 binary storage in local memory of per node when per-cpu NUMA
framework is enabled*

.. code-block:: text

    /* The .per_cpu section gets initialised to 0 at runtime. */
    #if IMAGE_BL31
    #define PER_CPU_SECTION
          .per_cpu (NOLOAD) : ALIGN(CACHE_WRITEBACK_GRANULE) {            \
          __PER_CPU_START__ = .;                                          \
          __PER_CPU_START_UNIT__ = .;                                     \
          KEEP(*(.per_cpu_base))                                          \
          *(SORT_BY_ALIGNMENT(.per_cpu*))                                 \
          __PER_CPU_END_UNIT__ = .;                                       \
          . = ALIGN(CACHE_WRITEBACK_GRANULE);                             \
          __PER_CPU_END_UNIT_CLA__ = .;                                   \
          __PER_CPU_UNIT_SECTION_SIZE__ =                                 \
          ABSOLUTE(__PER_CPU_END_UNIT_CLA__ - __PER_CPU_START_UNIT__);    \
          . = . + (PER_CPU_NODE_CORE_COUNT - 1)                           \
          * __PER_CPU_UNIT_SECTION_SIZE__;                                \
          __PER_CPU_END__ = .;                                            \
          }
    #endif /*IMAGE_BL31*/

The newly introduced linker changes also addresses a common performance issue in
modern multi-cpu systems—**cache thrashing**.

A performance issue known as **cache thrashing** arises when multiple CPUs
access different addresses that are on the same cache line. Although the
accessed variables may be logically independent, their proximity in memory can
result in repeated cache invalidations and reloads. This is because cache
coherency mechanisms operate at the granularity of cache lines (typically 64
bytes). If two CPUs attempt to write to two different addresses that fall within
the same cache line, the cache line is bounced back and forth between the cores,
incurring unnecessary overhead.

.. figure:: ../resources/diagrams/per_cpu_numa_cache_thrashing.png
   :alt: Illustration of Cache Thrashing from Per-CPU Data Collisions
   :align: center
   :width: 600px

*Figure: Two processors modifying different variables placed too closely in
memory, leading to cache thrashing*

To eliminate cache thrashing, this framework employs **linker-script-based
alignment**. It ensures:

- Placing all per-cpu variables into a **dedicated, aligned** section:
  `.per_cpu`
- Aligning that section using the cache granularity size
  (`CACHE_WRITEBACK_GRANULE`)
- Duplicating and spacing per-cpu units within the section for each core
  `PER_CPU_UNIT_SECTION_SIZE`, avoiding memory collisions

Definer Interfaces
------------------

The NUMA-Aware PER-CPU framework provides set of macros to define and declare
per-cpu objects efficiently in multi-node systems.

- **DECLARE_PER_CPU**

  Declares an external per-cpu object.

  .. code-block:: c

      #define DECLARE_PER_CPU(TYPE, NAME) \
          extern TYPE NAME

- **DEFINE_PER_CPU**

  Defines a per-cpu object and places it in the `.per_cpu` section.

  .. code-block:: c

      #define DEFINE_PER_CPU(TYPE, NAME) \
          TYPE NAME \
          __section(PER_CPU_SECTION_NAME)

Accessor Interfaces
-------------------

The NUMA-Aware PER-CPU framework provides set of macros to access per-cpu
objects efficiently in multi-node systems.

- **FOR_CPU_PTR(NAME, CPU)**
  Returns a pointer to the per-cpu object `NAME` for the specified CPU.

  .. code-block:: c

      #define FOR_CPU_PTR(NAME, CPU) __extension__		\
          ((__typeof__(&NAME))					\
          (per_cpu_compute_for_cpu_ptr((uint16_t)CPU, (uintptr_t)&NAME)))

- **THIS_CPU_PTR(NAME)**
  Returns a pointer to the per-cpu object `NAME` for the current CPU.

  .. code-block:: c

      #define THIS_CPU_PTR(NAME, ...) __extension__		\
          ((__typeof__(&NAME))					\
          (per_cpu_compute_this_cpu_ptr((uintptr_t)&NAME)))

- **FOR_CPU(NAME, CPU)**
  Returns the value of the per-cpu object `NAME` for the specified CPU.

  .. code-block:: c

      #define FOR_CPU(NAME, CPU) (*FOR_CPU_PTR(NAME, CPU))

- **THIS_CPU(NAME)**
  Returns the value of the per-cpu object `NAME` for the current CPU.

  .. code-block:: c

      #define THIS_CPU(NAME, ...) (*THIS_CPU_PTR(NAME))

The accessor interfaces take advantage of using `tpidr_el3` system register
(Thread ID Register at EL3). It stores the **base address of the current CPU's
`.per_cpu` section**. By setting up this register during early CPU
initialization (e.g., in the el3_entrypoint_common path), TF-A can avoid
repeated calculations or memory lookups when accessing per-cpu objects.

Instead of computing the per-cpu address dynamically using platform-level
functions (which could involve node discovery, offset arithmetic, and memory
dereferencing), TF-A can simply:

- Read `tpidr_el3` to get the base address of the current CPU's per-cpu data.
- Add the relative offset of the desired object within the `.per_cpu` section.
- Access the target object directly using this computed address.

This strategy significantly reduces access time by replacing a potentially
expensive memory access path with a single register read and offset addition. It
improves performance—particularly in hot paths like PSCI operations and context
switching taking advantage of fast-access system registers instead of traversing
interconnects.

Per-CPU Base Object
-------------------

The NUMA-Aware per-cpu framework provides a set of macros to define a single
*per-cpu base object*, which is placed at the beginning of the ``.per_cpu``
section.  This ensures that the most object is consistently located at a
known offset within the per-cpu memory region. In this framework, the
``percpu_data`` object is positioned at the base of the ``.per_cpu`` section.
This placement is particularly useful during the early stages of the BL31
firmware (EL3 runtime stage), where early initialization of ``cpu_ops``, ``crash
handling`` etc.  depends on predictable and efficient access to percpu_data.

The linker script snippet below demonstrates how the ``.per_cpu`` section is
structured to place base objects first, followed by other per-cpu variables
sorted by alignment:

.. code-block:: text

    __PER_CPU_START_UNIT__ = .;
    KEEP(*(.per_cpu_base))
    *(SORT_BY_ALIGNMENT(.per_cpu*))
    __PER_CPU_END_UNIT__ = .;

To define a per-cpu base object, the framework provides the following macro:

.. code-block:: c

    #define DEFINE_PER_CPU_BASE(TYPE, NAME)                 \
    TYPE NAME __section(".per_cpu_base");                   \
    char __unique_per_cpu_anchor_guard __attribute__((used))

.. code-block:: c

    #define DECLARE_PER_CPU_BASE(TYPE, NAME)                \
    DECLARE_PER_CPU(TYPE, NAME)

To access a per-cpu base object, the framework provides the following macro:

.. code-block:: c

    #define BASE_FOR_CPU_PTR(NAME, CPU) __extension__		\
    FOR_CPU_PTR(NAME, CPU)

.. code-block:: c

    #define BASE_THIS_CPU_PTR(NAME) __extension__               \
       ({                                                   \
               ((__typeof__(&NAME))                         \
               (read_tpidr_el3()));                         \
       })

For use in assembly routines, a corresponding macro version is also provided:

.. code-block:: text

    .macro base_this_cpu_ptr _reg
        mrs \_reg, tpidr_el3
    .endm

The base_this_cpu_ptr accessor is faster than this_cpu_ptr because it requires
only a single register read from tpidr_el3. Unlike this_cpu_ptr, it does not
involve additional computations or offset resolution.

Stub Mode Support
=================

The NUMA-Aware per-cpu framework includes a stub mode where per-cpu objects fall
to the default ``.bss`` section itself. This is to support platforms with
extremely constrained SRAM such that the sequence to resolve per-cpu accesses
itself could be considered costly. Due to varying number of platforms and memory
footprint requirements, the framework defaults to stub mode on all platforms
unless PER_CPU or NUMA_AWARE_PER_CPU is explicitly set to 1.

In stub mode, per-cpu objects are stored as regular global arrays in the
``.bss`` section. Each object is indexed by the CPU ID and spans
``PLATFORM_CORE_COUNT`` entries.

The stub mode maintains interface-level compatibility with the regular per-cpu
framework, supporting the same macro interfaces for declaring, defining, and
accessing per-cpu data.

Definer Interfaces
------------------

In stub mode, per-cpu objects are declared and defined using array-based
macros.

- **DEFINE_PER_CPU**

  Defines a per-cpu object as a statically allocated array:

  .. code-block:: c

      #define DEFINE_PER_CPU(TYPE, NAME) \
          TYPE NAME[PLATFORM_CORE_COUNT]

- **DECLARE_PER_CPU**

  Declares an external reference to a object array:

  .. code-block:: c

      #define DECLARE_PER_CPU(TYPE, NAME) \
          extern TYPE NAME[PLATFORM_CORE_COUNT]

- **DEFINE_PER_CPU_BASE / DECLARE_PER_CPU_BASE**

  These are aliases to the above macros and ensure compatibility with the
  base object interface:

  .. code-block:: c

      #define DEFINE_PER_CPU_BASE(TYPE, NAME) \
          DEFINE_PER_CPU(TYPE, NAME)

      #define DECLARE_PER_CPU_BASE(TYPE, NAME) \
          DECLARE_PER_CPU(TYPE, NAME)

Accessor Interfaces
-------------------

Stub mode provides the same access macros as the full implementation to
support portability.

- **FOR_CPU_PTR(NAME, CPU)**

  Returns a pointer to the object ``NAME`` for the specified CPU:

  .. code-block:: c

      #define FOR_CPU_PTR(NAME, CPU) \
          (&(NAME)[CPU])

- **FOR_CPU(NAME, CPU)**

  Returns the value of the object ``NAME`` for the specified CPU:

  .. code-block:: c

      #define FOR_CPU(NAME, CPU) \
          (*FOR_CPU_PTR(NAME, CPU))

- **THIS_CPU_PTR(NAME)**

  Returns a pointer to the object for the current CPU:

  .. code-block:: c

      #define THIS_CPU_PTR_NO_HINTS(NAME) \
          (&(NAME)[plat_my_core_pos()])

      #define THIS_CPU_PTR_HINTS(NAME, CPU) \
          (&(NAME)[CPU])

      #define GET_THIS_CPU_PTR_MACRO(_1, _2, NAME, ...) NAME

      #define THIS_CPU_PTR(...) \
          GET_THIS_CPU_PTR_MACRO(__VA_ARGS__, THIS_CPU_PTR_HINTS, \
          THIS_CPU_PTR_NO_HINTS)(__VA_ARGS__)

- **THIS_CPU(NAME)**

  Returns the value of the object for the current CPU:

  .. code-block:: c

      #define THIS_CPU(...) \
          (*THIS_CPU_PTR(__VA_ARGS__))

Optimized and Overloaded Accessors
----------------------------------

To minimize performance overhead in hot paths, the framework supports optional
CPU hints and AArch64-specific optimizations.

**CPU Hint Overloading**

In many cases, the CPU index is already available (e.g., stored in a loop
variable or local register). Passing this hint avoids a second call to
``plat_my_core_pos()``:

.. code-block:: c

    THIS_CPU_PTR(object);           // Uses plat_my_core_pos()
    THIS_CPU_PTR(object, cpu_id);   // Uses cpu_id directly

This flexibility is handled transparently via macro overloading.

**BASE_THIS_CPU_PTR()**

This macro provides a fast path for retrieving the base pointer of
base objects:

- On **non-AArch64** platforms, it aliases to ``THIS_CPU_PTR()``:

  .. code-block:: c

      #define BASE_THIS_CPU_PTR(...) \
          THIS_CPU_PTR(__VA_ARGS__)

- On **AArch64**, it reads the base address directly from ``tpidr_el3``,
  providing the most efficient access:

  .. code-block:: c

      #define BASE_THIS_CPU_PTR(NAME, ...) __extension__ \
          ({ \
              ((__typeof__(&NAME[0])) \
              (read_tpidr_el3())); \
          })

This allows early-boot routines (such as crash handlers and ``cpu_ops``) to
access per-cpu data without any address computation overhead.

Usage Example
=============

Platform Responsibilities
-------------------------

To enable per-cpu framework without NUMA support, simply set PER_CPU as 1 for
the platform of choice.

To integrate the NUMA-Aware PER-CPU Framework into a platform, the following
steps must be taken:

1. Enable the Framework
-------------------------

Set the build option in the platform makefile to enable the per-cpu framework:

.. code-block:: text

    PER_CPU := 1

Set the build option in the platform makefile to enable NUMA-aware per-cpu
support:

.. code-block:: text

    NUMA_AWARE_PER_CPU := 1

Platforms that are not multi-node needn't do anything as NUMA_AWARE_PER_CPU
option disabled (= 0) by default. In the case of 32-bit Images such as
BL32 sp_min, the framework gracefully falls back to the standard array access
using the default stub implementations provided in per_cpu_stubs.h

Note: If ``NUMA_AWARE_PER_CPU := 1``, then ``PER_CPU`` must also be set to
``1``.  This is automatically enforced in the Makefile. If ``PER_CPU`` is not
set, a warning is shown and it is overridden to ``1`` to maintain consistency.

.. code-block:: text

    ifeq ($(NUMA_AWARE_PER_CPU),1)
        ifneq ($(PER_CPU),1)
            $(warning NUMA_AWARE_PER_CPU=1 requires PER_CPU=1. Overriding PER_CPU.)
            override PER_CPU := 1
        endif
    endif

2. Define Core Distribution Per Node
------------------------------------

Define the number of cores per node (node) using:

.. code-block:: c

    #define PLATFORM_NODE_CORE_COUNT

For eg:, a dual-chip platform with 4 cores per chiplet should define this macro
as 4. This macro is used internally to determine memory layout and offsets for
each per-cpu data unit.

3. Provide Per-CPU Section Base Address Table
---------------------------------------------

Declare and initialize an array holding the base address of the `.per_cpu`
section for each node:

.. code-block:: c

    const uintptr_t per_cpu_nodes_base[] = {
        /* Base addresses per node (platform-specific) */
    };

This array allows efficient mapping from logical CPU IDs to physical memory
regions in multi-node systems.  Note: This is one example of how platforms can
define .per_cpu section base addresses.  Platforms are free to determine and
provide these addresses using other methods, such as device tree parsing,
platform-specific tables, or dynamic discovery logic. It is important to note
that the platform defined regions for holding remote per-cpu section should have
a page aligned base and size for page table mapping via the xlat library. This
is simply due to the fact that xlat requires page aligned address and size for
mapping an entry. per-cpu section by itself requires only CACHE_WRITEBACK_GRANULE
alignment for its base.

4. Implement Required Platform Hooks
------------------------------------

Provide the following platform-specific functions:

- **`plat_per_cpu_section_base(int cpu)`**
  Returns the base address of the `.per_cpu` section for the specified CPU.

- **`plat_zero_init_per_cpu_section(void)`**
  Used to zero-initialize the per-cpu section during early platform setup.

- **`plat_dcache_clean_per_cpu(void)`**
  Cleans the entire per-cpu section from the data cache. This ensures that any
  modifications made to per-cpu data are written back to memory, making them
  visible to other CPUs or system components that may access this memory. It is
  especially important on platforms that do not support hardware managed
  coherency early in the boot.

- **`plat_dcache_invalidate_per_cpu(void)`**
  Invalidates the data cache lines associated with per-cpu-related objects
  (e.g., `per_cpu_nodes_base`). This operation discards potentially stale data
  from the cache and forces subsequent accesses to fetch fresh values from
  memory. It is especially important on platforms that do not support hardware
  managed coherency early in the boot.

Future Work
===========

While the current NUMA-Aware per-cpu framework provides robust support for
defining and accessing individual per-cpu objects, there are still enhancements
planned to extend its capabilities.

- **Array Access Support:** Access to arrays is not fully supported yet (e.g.,
  `static psci_stat_t
  psci_cpu_stat[PLATFORM_CORE_COUNT][PLAT_MAX_PWR_LVL_STATES];`). The current
  stubs and access macros require minor adjustments to correctly handle arrays
  across NUMA nodes. Enhancing the framework to support array indexing and
  pointer arithmetic seamlessly within the `.per_cpu` section is a planned
  improvement.

References
==========

- Original Presentation: https://www.trustedfirmware.org/docs/NUMA-aware-PER-CPU-framework-18Jul24.pdf

--------------

*Copyright (c) 2025, Arm Limited and Contributors. All rights reserved.*
