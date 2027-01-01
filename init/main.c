/*
 *  linux/init/main.c
 *
 *  Copyright (C) 1991, 1992  Linus Torvalds
 *
 *  GK 2/5/95  -  Changed to support mounting root fs via NFS
 *  Added initrd & change_root: Werner Almesberger & Hans Lermen, Feb '96
 *  Moan early if gcc is old, avoiding bogus kernels - Paul Gortmaker, May '96
 *  Simplified starting of init:  Michael A. Griffith <grif@acm.org>
 */

#define DEBUG		/* Enable initcall_debug */

#include <linux/types.h>
#include <linux/extable.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/binfmts.h>
#include <linux/kernel.h>
#include <linux/syscalls.h>
#include <linux/stackprotector.h>
#include <linux/string.h>
#include <linux/ctype.h>
#include <linux/delay.h>
#include <linux/ioport.h>
#include <linux/init.h>
#include <linux/initrd.h>
#include <linux/bootmem.h>
#include <linux/acpi.h>
#include <linux/console.h>
#include <linux/nmi.h>
#include <linux/percpu.h>
#include <linux/kmod.h>
#include <linux/vmalloc.h>
#include <linux/kernel_stat.h>
#include <linux/start_kernel.h>
#include <linux/security.h>
#include <linux/smp.h>
#include <linux/profile.h>
#include <linux/kfence.h>
#include <linux/rcupdate.h>
#include <linux/moduleparam.h>
#include <linux/kallsyms.h>
#include <linux/writeback.h>
#include <linux/cpu.h>
#include <linux/cpuset.h>
#include <linux/cgroup.h>
#include <linux/efi.h>
#include <linux/tick.h>
#include <linux/sched/isolation.h>
#include <linux/interrupt.h>
#include <linux/taskstats_kern.h>
#include <linux/delayacct.h>
#include <linux/kernfs.h>
#include <linux/unistd.h>
#include <linux/utsname.h>
#include <linux/rmap.h>
#include <linux/mempolicy.h>
#include <linux/key.h>
#include <linux/buffer_head.h>
#include <linux/page_ext.h>
#include <linux/debug_locks.h>
#include <linux/debugobjects.h>
#include <linux/lockdep.h>
#include <linux/kmemleak.h>
#include <linux/pid_namespace.h>
#include <linux/device.h>
#include <linux/kthread.h>
#include <linux/sched.h>
#include <linux/sched/debug.h>
#include <linux/sched/init.h>
#include <linux/timekeeping.h>
#include <linux/blkdev.h>
#include <linux/genhd.h>
#include <linux/buffer_head.h>
#include <linux/reboot.h>
#include <linux/io.h>
#include <linux/signal.h>
#include <linux/idr.h>
#include <linux/kgdb.h>
#include <linux/ftrace.h>
#include <linux/async.h>
#include <linux/sfi.h>
#include <linux/shmem_fs.h>
#include <linux/slab.h>
#include <linux/perf_event.h>
#include <linux/ptrace.h>
#include <linux/pti.h>
#include <linux/blkdev.h>
#include <linux/elevator.h>
#include <linux/sched/clock.h>
#include <linux/sched/task.h>
#include <linux/sched/task_stack.h>
#include <linux/context_tracking.h>
#include <linux/random.h>
#include <linux/list.h>
#include <linux/integrity.h>
#include <linux/proc_ns.h>
#include <linux/io.h>
#include <linux/cache.h>
#include <linux/rodata_test.h>
#include <linux/jump_label.h>
#include <linux/mem_encrypt.h>
#include <linux/pstore_ram.h>

#include <asm/io.h>
#include <asm/setup.h>
#include <asm/sections.h>
#include <asm/cacheflush.h>

#define CREATE_TRACE_POINTS
#include <trace/events/initcall.h>

static int kernel_init(void *);

extern void init_IRQ(void);
extern void radix_tree_init(void);

/*
 * Debug helper: via this flag we know that we are in 'early bootup code'
 * where only the boot processor is running with IRQ disabled.  This means
 * two things - IRQ must not be enabled before the flag is cleared and some
 * operations which are not allowed with IRQ disabled are allowed while the
 * flag is set.
 */
bool early_boot_irqs_disabled __read_mostly;

enum system_states system_state __read_mostly;
EXPORT_SYMBOL(system_state);

/*
 * Boot command-line arguments
 */
#define MAX_INIT_ARGS CONFIG_INIT_ENV_ARG_LIMIT
#define MAX_INIT_ENVS CONFIG_INIT_ENV_ARG_LIMIT

extern void time_init(void);
/* Default late time init is NULL. archs can override this later. */
void (*__initdata late_time_init)(void);

/* Untouched command line saved by arch-specific code. */
char __initdata boot_command_line[COMMAND_LINE_SIZE];
/* Untouched saved command line (eg. for /proc) */
char *saved_command_line;
EXPORT_SYMBOL_GPL(saved_command_line);
/* Command line for parameter parsing */
static char *static_command_line;
/* Command line for per-initcall parameter parsing */
static char *initcall_command_line;

static char *execute_command;
static char *ramdisk_execute_command;

/*
 * Used to generate warnings if static_key manipulation functions are used
 * before jump_label_init is called.
 */
bool static_key_initialized __read_mostly;
EXPORT_SYMBOL_GPL(static_key_initialized);

//ASUS_BSP add asus_hw_id++++
int g_asus_hw_id = 999;
EXPORT_SYMBOL(g_asus_hw_id);

static int get_hw_id(char *str)
{
    char hw_id_str[4] = {0};
    strncpy(hw_id_str, str, sizeof(hw_id_str));

    if (0 == strncmp(hw_id_str, "EVB", sizeof(hw_id_str))) {
        g_asus_hw_id = 0;
    } else if (0 == strncmp(hw_id_str, "SR1", sizeof(hw_id_str))) {
        g_asus_hw_id = 1;
    } else if (0 == strncmp(hw_id_str, "SR2", sizeof(hw_id_str))) {
        g_asus_hw_id = 2;
    } else if (0 == strncmp(hw_id_str, "ER", sizeof(hw_id_str))) {
        g_asus_hw_id = 3;
    } else if (0 == strncmp(hw_id_str, "ER2", sizeof(hw_id_str))) {
        g_asus_hw_id = 4;
    } else if (0 == strncmp(hw_id_str, "ER3", sizeof(hw_id_str))) {
        g_asus_hw_id = 5;
    } else {
        pr_err(" unknown hw_id_str = %s\n ", hw_id_str);
    }

    pr_err(" asus_hw_id = %d\n ", g_asus_hw_id);

	return 0;
}
__setup("HW=", get_hw_id);
//ASUS_BSP add asus_hw_id++++

//ASUS_BSP add charger_mode flag+++
bool g_charger_mode = false;
static int set_charger_mode(char *str)
{
    if ( strcmp("charger", str) == 0 )
        g_charger_mode = true;
    else
        g_charger_mode = false;

    pr_err("[Charger]g_charger_mode = %d\n", g_charger_mode);
    return 0;
}
__setup("androidboot.mode=", set_charger_mode);
EXPORT_SYMBOL(g_charger_mode);
//ASUS_BSP add charger_mode flag---

//[+++]ASUS : Add for COUNTRY
bool g_Country_RU = false;
bool g_Country_WW = false;
static int get_country_code(char *str)
{

    if ( strcmp("RU", str) == 0 )
        g_Country_RU = true;
    else 
        g_Country_WW = true;

    printk("COUNTRY=%s\n", str);
    return 0;
}
__setup("CountryCode=", get_country_code);
EXPORT_SYMBOL(g_Country_RU);
EXPORT_SYMBOL(g_Country_WW);
//[---]ASUS : Add for COUNTRY

/*
 * If set, this is an indication to the drivers that reset the underlying
 * device before going ahead with the initialization otherwise driver might
 * rely on the BIOS and skip the reset operation.
 *
 * This is useful if kernel is booting in an unreliable environment.
 * For ex. kdump situation where previous kernel has crashed, BIOS has been
 * skipped and devices will be in unknown state.
 */
unsigned int reset_devices;
EXPORT_SYMBOL(reset_devices);

static int __init set_reset_devices(char *str)
{
	reset_devices = 1;
	return 1;
}

__setup("reset_devices", set_reset_devices);

static const char *argv_init[MAX_INIT_ARGS+2] = { "init", NULL, };
const char *envp_init[MAX_INIT_ENVS+2] = { "HOME=/", "TERM=linux", NULL, };
static const char *panic_later, *panic_param;

extern const struct obs_kernel_param __setup_start[], __setup_end[];

static bool __init obsolete_checksetup(char *line)
{
	const struct obs_kernel_param *p;
	bool had_early_param = false;

	p = __setup_start;
	do {
		int n = strlen(p->str);
		if (parameqn(line, p->str, n)) {
			if (p->early) {
				/* Already done in parse_early_param?
				 * (Needs exact match on param part).
				 * Keep iterating, as we can have early
				 * params and __setups of same names 8( */
				if (line[n] == '\0' || line[n] == '=')
					had_early_param = true;
			} else if (!p->setup_func) {
				pr_warn("Parameter %s is obsolete, ignored\n",
					p->str);
				return true;
			} else if (p->setup_func(line + n))
				return true;
		}
		p++;
	} while (p < __setup_end);

	return had_early_param;
}

char lcd_id1[64] = {0};
EXPORT_SYMBOL(lcd_id1);

static int get_lcd_Id(char *str)
{
    strncpy(lcd_id1, str, sizeof(lcd_id1));
    pr_err(" [Display]lcd_id1 = 0x%s\n ", lcd_id1);

	return 0;
}
__setup("LCD_ID1=", get_lcd_Id);

char lcd_stage_id[64] = {0};
EXPORT_SYMBOL(lcd_stage_id);

static int get_lcd_stageId(char *str)
{
    strncpy(lcd_stage_id, str, sizeof(lcd_stage_id));
    pr_err(" [Display]lcd_stage_id = %s\n ", lcd_stage_id);

	return 0;
}
__setup("StageID=", get_lcd_stageId);

//ASUS_BSP add asus_prj_id++++
int g_asus_prj_id = 0;
EXPORT_SYMBOL(g_asus_prj_id);

static int get_prj_id(char *str)
{
    char prj_id_str[10] = {0};
    strncpy(prj_id_str, str, sizeof(prj_id_str));

    if (0 == strncmp(prj_id_str, "ZS620KL", sizeof(prj_id_str))) {
        g_asus_prj_id = 0;
    } else if (0 == strncmp(prj_id_str, "ZS620KL2", sizeof(prj_id_str))) {
        g_asus_prj_id = 1;
    } else {
        pr_err(" unknown prj_id_str = %s\n ", prj_id_str);
    }

    pr_err(" asus_prj_id = %d\n ", g_asus_prj_id);

	return 0;
}
__setup("PRJ=", get_prj_id);
//ASUS_BSP add asus_prj_id++++

//ASUS_BSP add bat_reload_condition++++
int g_bat_reload_cond = 0;
EXPORT_SYMBOL(g_bat_reload_cond);

static int get_bat_reload_condition(char *str)
{
    char reload_cond_str[2] = {0};
    strncpy(reload_cond_str, str, sizeof(reload_cond_str));

    if (0 == strncmp(reload_cond_str, "0", sizeof(reload_cond_str))) {
        g_bat_reload_cond = 0;
    } else if (0 == strncmp(reload_cond_str, "1", sizeof(reload_cond_str))) {
        g_bat_reload_cond = 1;
    } else if (0 == strncmp(reload_cond_str, "2", sizeof(reload_cond_str))) {
        g_bat_reload_cond = 2;
    } else {
        pr_err(" unknown reload_cond_str = %s\n ", reload_cond_str);
    }

    pr_err(" g_bat_reload_cond = %d\n ", g_bat_reload_cond);

	return 0;
}
__setup("bat_reload_cond=", get_bat_reload_condition);
//ASUS_BSP add bat_reload_condition----

/*
 * This should be approx 2 Bo*oMips to start (note initial shift), and will
 * still work even if initially too large, it will just take slightly longer
 */
unsigned long loops_per_jiffy = (1<<12);
EXPORT_SYMBOL(loops_per_jiffy);

static int __init debug_kernel(char *str)
{
	console_loglevel = CONSOLE_LOGLEVEL_DEBUG;
	return 0;
}

static int __init quiet_kernel(char *str)
{
	console_loglevel = CONSOLE_LOGLEVEL_QUIET;
	return 0;
}

early_param("debug", debug_kernel);
early_param("quiet", quiet_kernel);

static int __init loglevel(char *str)
{
	int newlevel;

	/*
	 * Only update loglevel value when a correct setting was passed,
	 * to prevent blind crashes (when loglevel being set to 0) that
	 * are quite hard to debug
	 */
	if (get_option(&str, &newlevel)) {
		console_loglevel = newlevel;
		return 0;
	}

	return -EINVAL;
}

early_param("loglevel", loglevel);

/* Change NUL term back to "=", to make "param" the whole string. */
static int __init repair_env_string(char *param, char *val,
				    const char *unused, void *arg)
{
	if (val) {
		/* param=val or param="val"? */
		if (val == param+strlen(param)+1)
			val[-1] = '=';
		else if (val == param+strlen(param)+2) {
			val[-2] = '=';
			memmove(val-1, val, strlen(val)+1);
			val--;
		} else
			BUG();
	}
	return 0;
}

/* Anything after -- gets handed straight to init. */
static int __init set_init_arg(char *param, char *val,
			       const char *unused, void *arg)
{
	unsigned int i;

	if (panic_later)
		return 0;

	repair_env_string(param, val, unused, NULL);

	for (i = 0; argv_init[i]; i++) {
		if (i == MAX_INIT_ARGS) {
			panic_later = "init";
			panic_param = param;
			return 0;
		}
	}
	argv_init[i] = param;
	return 0;
}

/*
 * Unknown boot options get handed to init, unless they look like
 * unused parameters (modprobe will find them in /proc/cmdline).
 */
static int __init unknown_bootoption(char *param, char *val,
				     const char *unused, void *arg)
{
	repair_env_string(param, val, unused, NULL);

	/* Handle obsolete-style parameters */
	if (obsolete_checksetup(param))
		return 0;

	/* Unused module parameter. */
	if (strchr(param, '.') && (!val || strchr(param, '.') < val))
		return 0;

	if (panic_later)
		return 0;

	if (val) {
		/* Environment option */
		unsigned int i;
		for (i = 0; envp_init[i]; i++) {
			if (i == MAX_INIT_ENVS) {
				panic_later = "env";
				panic_param = param;
			}
			if (!strncmp(param, envp_init[i], val - param))
				break;
		}
		envp_init[i] = param;
	} else {
		/* Command line option */
		unsigned int i;
		for (i = 0; argv_init[i]; i++) {
			if (i == MAX_INIT_ARGS) {
				panic_later = "init";
				panic_param = param;
			}
		}
		argv_init[i] = param;
	}
	return 0;
}

static int __init init_setup(char *str)
{
	unsigned int i;

	execute_command = str;
	/*
	 * In case LILO is going to boot us with default command line,
	 * it prepends "auto" before the whole cmdline which makes
	 * the shell think it should execute a script with such name.
	 * So we ignore all arguments entered _before_ init=... [MJ]
	 */
	for (i = 1; i < MAX_INIT_ARGS; i++)
		argv_init[i] = NULL;
	return 1;
}
__setup("init=", init_setup);

static int __init rdinit_setup(char *str)
{
	unsigned int i;

	ramdisk_execute_command = str;
	/* See "auto" comment in init_setup */
	for (i = 1; i < MAX_INIT_ARGS; i++)
		argv_init[i] = NULL;
	return 1;
}
__setup("rdinit=", rdinit_setup);

#ifndef CONFIG_SMP
static const unsigned int setup_max_cpus = NR_CPUS;
static inline void setup_nr_cpu_ids(void) { }
static inline void smp_prepare_cpus(unsigned int maxcpus) { }
#endif

/*
 * We need to store the untouched command line for future reference.
 * We also need to store the touched command line since the parameter
 * parsing is performed in place, and we should allow a component to
 * store reference of name/value for future reference.
 */
static void __init setup_command_line(char *command_line)
{
	saved_command_line =
		memblock_virt_alloc(strlen(boot_command_line) + 1, 0);
	initcall_command_line =
		memblock_virt_alloc(strlen(boot_command_line) + 1, 0);
	static_command_line = memblock_virt_alloc(strlen(command_line) + 1, 0);
	strcpy(saved_command_line, boot_command_line);
	strcpy(static_command_line, command_line);
}

/*
 * We need to finalize in a non-__init function or else race conditions
 * between the root thread and the init thread may cause start_kernel to
 * be reaped by free_initmem before the root thread has proceeded to
 * cpu_idle.
 *
 * gcc-3.4 accidentally inlines this function, so use noinline.
 */

static __initdata DECLARE_COMPLETION(kthreadd_done);

static noinline void __ref rest_init(void)
{
	struct task_struct *tsk;
	int pid;

	rcu_scheduler_starting();
	/*
	 * We need to spawn init first so that it obtains pid 1, however
	 * the init task will end up wanting to create kthreads, which, if
	 * we schedule it before we create kthreadd, will OOPS.
	 */
	pid = kernel_thread(kernel_init, NULL, CLONE_FS);
	/*
	 * Pin init on the boot CPU. Task migration is not properly working
	 * until sched_init_smp() has been run. It will set the allowed
	 * CPUs for init to the non isolated CPUs.
	 */
	rcu_read_lock();
	tsk = find_task_by_pid_ns(pid, &init_pid_ns);
	set_cpus_allowed_ptr(tsk, cpumask_of(smp_processor_id()));
	rcu_read_unlock();

	numa_default_policy();
	pid = kernel_thread(kthreadd, NULL, CLONE_FS | CLONE_FILES);
	rcu_read_lock();
	kthreadd_task = find_task_by_pid_ns(pid, &init_pid_ns);
	rcu_read_unlock();

	/*
	 * Enable might_sleep() and smp_processor_id() checks.
	 * They cannot be enabled earlier because with CONFIG_PREEMPT=y
	 * kernel_thread() would trigger might_sleep() splats. With
	 * CONFIG_PREEMPT_VOLUNTARY=y the init task might have scheduled
	 * already, but it's stuck on the kthreadd_done completion.
	 */
	system_state = SYSTEM_SCHEDULING;

	complete(&kthreadd_done);

	/*
	 * The boot idle thread must execute schedule()
	 * at least once to get things moving:
	 */
	schedule_preempt_disabled();
	/* Call into cpu_idle with preempt disabled */
	cpu_startup_entry(CPUHP_ONLINE);
}

/* Check for early params. */
static int __init do_early_param(char *param, char *val,
				 const char *unused, void *arg)
{
	const struct obs_kernel_param *p;

	for (p = __setup_start; p < __setup_end; p++) {
		if ((p->early && parameq(param, p->str)) ||
		    (strcmp(param, "console") == 0 &&
		     strcmp(p->str, "earlycon") == 0)
		) {
			if (p->setup_func(val) != 0)
				pr_warn("Malformed early option '%s'\n", param);
		}
	}
	/* We accept everything at this stage. */
	return 0;
}

void __init parse_early_options(char *cmdline)
{
	parse_args("early options", cmdline, NULL, 0, 0, 0, NULL,
		   do_early_param);
}

/* Arch code calls this early on, or if not, just before other parsing. */
void __init parse_early_param(void)
{
	static int done __initdata;
	static char tmp_cmdline[COMMAND_LINE_SIZE] __initdata;

	if (done)
		return;

	/* All fall through to do_early_param. */
	strlcpy(tmp_cmdline, boot_command_line, COMMAND_LINE_SIZE);
	parse_early_options(tmp_cmdline);
	done = 1;
}

void __init __weak arch_post_acpi_subsys_init(void) { }

void __init __weak smp_setup_processor_id(void)
{
}

# if THREAD_SIZE >= PAGE_SIZE
void __init __weak thread_stack_cache_init(void)
{
}
#endif

bool initcall_debug;
core_param(initcall_debug, initcall_debug, bool, 0644);

#ifdef TRACEPOINTS_ENABLED
static void __init initcall_debug_enable(void);
#else
static inline void initcall_debug_enable(void)
{
}
#endif

/* Report memory auto-initialization states for this boot. */
static void __init report_meminit(void)
{
	const char *stack;

	if (IS_ENABLED(CONFIG_INIT_STACK_ALL_PATTERN))
		stack = "all(pattern)";
	else if (IS_ENABLED(CONFIG_INIT_STACK_ALL_ZERO))
		stack = "all(zero)";
	else if (IS_ENABLED(CONFIG_GCC_PLUGIN_STRUCTLEAK_BYREF_ALL))
		stack = "byref_all(zero)";
	else if (IS_ENABLED(CONFIG_GCC_PLUGIN_STRUCTLEAK_BYREF))
		stack = "byref(zero)";
	else if (IS_ENABLED(CONFIG_GCC_PLUGIN_STRUCTLEAK_USER))
		stack = "__user(zero)";
	else
		stack = "off";

	pr_info("mem auto-init: stack:%s, heap alloc:%s, heap free:%s\n",
		stack, want_init_on_alloc(GFP_KERNEL) ? "on" : "off",
		want_init_on_free() ? "on" : "off");
	if (want_init_on_free())
		pr_info("mem auto-init: clearing system memory may take some time...\n");
}

/*
 * Set up kernel memory allocators
 */
static void __init mm_init(void)
{
	/*
	 * page_ext requires contiguous pages,
	 * bigger than MAX_ORDER unless SPARSEMEM.
	 */
	page_ext_init_flatmem();
	kfence_alloc_pool();
	report_meminit();
	mem_init();
	/* page_owner must be initialized after buddy is ready */
	page_ext_init_flatmem_late();
	kmem_cache_init();
	pgtable_init();
	vmalloc_init();
	ioremap_huge_init();
	/* Should be run before the first non-init thread is created */
	init_espfix_bsp();
	/* Should be run after espfix64 is set up. */
	pti_init();
}

asmlinkage __visible void __init start_kernel(void)
{
	char *command_line;
	char *after_dashes;

	set_task_stack_end_magic(&init_task);
	smp_setup_processor_id();
	debug_objects_early_init();

	cgroup_init_early();

	local_irq_disable();
	early_boot_irqs_disabled = true;

	/*
	 * Interrupts are still disabled. Do necessary setups, then
	 * enable them.
	 */
	boot_cpu_init();
	page_address_init();
	pr_notice("%s", linux_banner);
	setup_arch(&command_line);
	mm_init_cpumask(&init_mm);
	setup_command_line(command_line);
	setup_nr_cpu_ids();
	setup_per_cpu_areas();
	smp_prepare_boot_cpu();	/* arch-specific boot-cpu hooks */
	boot_cpu_hotplug_init();

	build_all_zonelists(NULL);
	page_alloc_init();

	pr_notice("Kernel command line: %s\n", boot_command_line);
	/* parameters may set static keys */
	jump_label_init();
	parse_early_param();
	after_dashes = parse_args("Booting kernel",
				  static_command_line, __start___param,
				  __stop___param - __start___param,
				  -1, -1, NULL, &unknown_bootoption);
	if (!IS_ERR_OR_NULL(after_dashes))
		parse_args("Setting init args", after_dashes, NULL, 0, -1, -1,
			   NULL, set_init_arg);

	/* Architectural and non-timekeeping rng init, before allocator init */
	random_init_early(command_line);

	/*
	 * These use large bootmem allocations and must precede
	 * kmem_cache_init()
	 */
	setup_log_buf(0);
	vfs_caches_init_early();
	sort_main_extable();
	trap_init();
	mm_init();

	ftrace_init();

	/* trace_printk can be enabled here */
	early_trace_init();

	/*
	 * Set up the scheduler prior starting any interrupts (such as the
	 * timer interrupt). Full topology setup happens at smp_init()
	 * time - but meanwhile we still have a functioning scheduler.
	 */
	sched_init();
	/*
	 * Disable preemption - early bootup scheduling is extremely
	 * fragile until we cpu_idle() for the first time.
	 */
	preempt_disable();
	if (WARN(!irqs_disabled(),
		 "Interrupts were enabled *very* early, fixing it\n"))
		local_irq_disable();
	radix_tree_init();

	/*
	 * Set up housekeeping before setting up workqueues to allow the unbound
	 * workqueue to take non-housekeeping into account.
	 */
	housekeeping_init();

	/*
	 * Allow workqueue creation and work item queueing/cancelling
	 * early.  Work item execution depends on kthreads and starts after
	 * workqueue_init().
	 */
	workqueue_init_early();

	rcu_init();

	/* Trace events are available after this */
	trace_init();

	if (initcall_debug)
		initcall_debug_enable();

	context_tracking_init();
	/* init some links before init_ISA_irqs() */
	early_irq_init();
	init_IRQ();
	tick_init();
	rcu_init_nohz();
	init_timers();
	hrtimers_init();
	softirq_init();
	timekeeping_init();
	time_init();

	/* This must be after timekeeping is initialized */
	random_init();

	/* These make use of the fully initialized rng */
	kfence_init();
	boot_init_stack_canary();

	perf_event_init();
	profile_init();
	call_function_init();
	WARN(!irqs_disabled(), "Interrupts were enabled early\n");

	early_boot_irqs_disabled = false;
	local_irq_enable();

	kmem_cache_init_late();

	/*
	 * HACK ALERT! This is early. We're enabling the console before
	 * we've done PCI setups etc, and console_init() must be aware of
	 * this. But we do want output early, in case something goes wrong.
	 */
	console_init();
	if (panic_later)
		panic("Too many boot %s vars at `%s'", panic_later,
		      panic_param);

	lockdep_init();

	/*
	 * Need to run this when irqs are enabled, because it wants
	 * to self-test [hard/soft]-irqs on/off lock inversion bugs
	 * too:
	 */
	locking_selftest();

#ifdef CONFIG_BLK_DEV_INITRD
	if (initrd_start && !initrd_below_start_ok &&
	    page_to_pfn(virt_to_page((void *)initrd_start)) < min_low_pfn) {
		pr_crit("initrd overwritten (0x%08lx < 0x%08lx) - disabling it.\n",
		    page_to_pfn(virt_to_page((void *)initrd_start)),
		    min_low_pfn);
		initrd_start = 0;
	}
#endif
	kmemleak_init();
	debug_objects_mem_init();
	setup_per_cpu_pageset();
	numa_policy_init();
	acpi_early_init();
	if (late_time_init)
		late_time_init();
	sched_clock_init();
	calibrate_delay();

	arch_cpu_finalize_init();

	pid_idr_init();
	anon_vma_init();
#ifdef CONFIG_X86
	if (efi_enabled(EFI_RUNTIME_SERVICES))
		efi_enter_virtual_mode();
#endif
	thread_stack_cache_init();
	cred_init();
	fork_init();
	proc_caches_init();
	uts_ns_init();
	buffer_init();
	key_init();
	security_init();
	dbg_late_init();
	vfs_caches_init();
	pagecache_init();
	signals_init();
	seq_file_init();
	proc_root_init();
	nsfs_init();
	cpuset_init();
	cgroup_init();
	taskstats_init_early();
	delayacct_init();


	acpi_subsystem_init();
	arch_post_acpi_subsys_init();
	sfi_init_late();

	if (efi_enabled(EFI_RUNTIME_SERVICES)) {
		efi_free_boot_services();
	}

	/* Do the rest non-__init'ed, we're now alive */
	rest_init();

	prevent_tail_call_optimization();
}

/* Call all constructor functions linked into the kernel. */
static void __init do_ctors(void)
{
#ifdef CONFIG_CONSTRUCTORS
	ctor_fn_t *fn = (ctor_fn_t *) __ctors_start;

	for (; fn < (ctor_fn_t *) __ctors_end; fn++)
		(*fn)();
#endif
}

#ifdef CONFIG_KALLSYMS
struct blacklist_entry {
	struct list_head next;
	char *buf;
};

static __initdata_or_module LIST_HEAD(blacklisted_initcalls);

static int __init initcall_blacklist(char *str)
{
	char *str_entry;
	struct blacklist_entry *entry;

	/* str argument is a comma-separated list of functions */
	do {
		str_entry = strsep(&str, ",");
		if (str_entry) {
			pr_debug("blacklisting initcall %s\n", str_entry);
			entry = alloc_bootmem(sizeof(*entry));
			entry->buf = alloc_bootmem(strlen(str_entry) + 1);
			strcpy(entry->buf, str_entry);
			list_add(&entry->next, &blacklisted_initcalls);
		}
	} while (str_entry);

	return 1;
}

static bool __init_or_module initcall_blacklisted(initcall_t fn)
{
	struct blacklist_entry *entry;
	char fn_name[KSYM_SYMBOL_LEN];
	unsigned long addr;

	if (list_empty(&blacklisted_initcalls))
		return false;

	addr = (unsigned long) dereference_function_descriptor(fn);
	sprint_symbol_no_offset(fn_name, addr);

	/*
	 * fn will be "function_name [module_name]" where [module_name] is not
	 * displayed for built-in init functions.  Strip off the [module_name].
	 */
	strreplace(fn_name, ' ', '\0');

	list_for_each_entry(entry, &blacklisted_initcalls, next) {
		if (!strcmp(fn_name, entry->buf)) {
			pr_debug("initcall %s blacklisted\n", fn_name);
			return true;
		}
	}

	return false;
}
#else
static int __init initcall_blacklist(char *str)
{
	pr_warn("initcall_blacklist requires CONFIG_KALLSYMS\n");
	return 0;
}

static bool __init_or_module initcall_blacklisted(initcall_t fn)
{
	return false;
}
#endif
__setup("initcall_blacklist=", initcall_blacklist);

static __init_or_module void
trace_initcall_start_cb(void *data, initcall_t fn)
{
	ktime_t *calltime = (ktime_t *)data;

	pr_info("calling  %pF @ %i\n", fn, task_pid_nr(current));
	*calltime = ktime_get();
}

static __init_or_module void
trace_initcall_finish_cb(void *data, initcall_t fn, int ret)
{
	ktime_t *calltime = (ktime_t *)data;
	ktime_t delta, rettime;
	unsigned long long duration;

	rettime = ktime_get();
	delta = ktime_sub(rettime, *calltime);
	duration = (unsigned long long) ktime_to_ns(delta) >> 10;
	pr_info("initcall %pF returned %d after %lld usecs\n",
		 fn, ret, duration);
}

static ktime_t initcall_calltime;

#ifdef TRACEPOINTS_ENABLED
static void __init initcall_debug_enable(void)
{
	int ret;

	ret = register_trace_initcall_start(trace_initcall_start_cb,
					    &initcall_calltime);
	ret |= register_trace_initcall_finish(trace_initcall_finish_cb,
					      &initcall_calltime);
	WARN(ret, "Failed to register initcall tracepoints\n");
}
# define do_trace_initcall_start	trace_initcall_start
# define do_trace_initcall_finish	trace_initcall_finish
#else
static inline void do_trace_initcall_start(initcall_t fn)
{
	if (!initcall_debug)
		return;
	trace_initcall_start_cb(&initcall_calltime, fn);
}
static inline void do_trace_initcall_finish(initcall_t fn, int ret)
{
	if (!initcall_debug)
		return;
	trace_initcall_finish_cb(&initcall_calltime, fn, ret);
}
#endif /* !TRACEPOINTS_ENABLED */

int __init_or_module do_one_initcall(initcall_t fn)
{
	int count = preempt_count();
	char msgbuf[64];
	int ret;

	if (initcall_blacklisted(fn))
		return -EPERM;

	do_trace_initcall_start(fn);
	ret = fn();
	do_trace_initcall_finish(fn, ret);

	msgbuf[0] = 0;

	if (preempt_count() != count) {
		sprintf(msgbuf, "preemption imbalance ");
		preempt_count_set(count);
	}
	if (irqs_disabled()) {
		strlcat(msgbuf, "disabled interrupts ", sizeof(msgbuf));
		local_irq_enable();
	}
	WARN(msgbuf[0], "initcall %pF returned with %s\n", fn, msgbuf);

	add_latent_entropy();
	return ret;
}


extern initcall_entry_t __initcall_start[];
extern initcall_entry_t __initcall0_start[];
extern initcall_entry_t __initcall1_start[];
extern initcall_entry_t __initcall2_start[];
extern initcall_entry_t __initcall3_start[];
extern initcall_entry_t __initcall4_start[];
extern initcall_entry_t __initcall5_start[];
extern initcall_entry_t __initcall6_start[];
extern initcall_entry_t __initcall7_start[];
extern initcall_entry_t __initcall_end[];

static initcall_entry_t *initcall_levels[] __initdata = {
	__initcall0_start,
	__initcall1_start,
	__initcall2_start,
	__initcall3_start,
	__initcall4_start,
	__initcall5_start,
	__initcall6_start,
	__initcall7_start,
	__initcall_end,
};

/* Keep these in sync with initcalls in include/linux/init.h */
static char *initcall_level_names[] __initdata = {
	"pure",
	"core",
	"postcore",
	"arch",
	"subsys",
	"fs",
	"device",
	"late",
};

static void __init do_initcall_level(int level)
{
	initcall_entry_t *fn;

	strcpy(initcall_command_line, saved_command_line);
	parse_args(initcall_level_names[level],
		   initcall_command_line, __start___param,
		   __stop___param - __start___param,
		   level, level,
		   NULL, &repair_env_string);

	trace_initcall_level(initcall_level_names[level]);
	for (fn = initcall_levels[level]; fn < initcall_levels[level+1]; fn++)
		do_one_initcall(initcall_from_entry(fn));
}

static void __init do_initcalls(void)
{
	int level;

	for (level = 0; level < ARRAY_SIZE(initcall_levels) - 1; level++)
		do_initcall_level(level);
}

/*
 * Ok, the machine is now initialized. None of the devices
 * have been touched yet, but the CPU subsystem is up and
 * running, and memory and process management works.
 *
 * Now we can finally start doing some real work..
 */
static void __init do_basic_setup(void)
{
	cpuset_init_smp();
	shmem_init();
	driver_init();
	init_irq_proc();
	do_ctors();
	usermodehelper_enable();
	do_initcalls();
}

static void __init do_pre_smp_initcalls(void)
{
	initcall_entry_t *fn;

	trace_initcall_level("early");
	for (fn = __initcall_start; fn < __initcall0_start; fn++)
		do_one_initcall(initcall_from_entry(fn));
}

/*
 * This function requests modules which should be loaded by default and is
 * called twice right after initrd is mounted and right before init is
 * exec'd.  If such modules are on either initrd or rootfs, they will be
 * loaded before control is passed to userland.
 */
void __init load_default_modules(void)
{
	load_default_elevator_module();
}

static int run_init_process(const char *init_filename)
{
	argv_init[0] = init_filename;
	pr_info("Run %s as init process\n", init_filename);
	return do_execve(getname_kernel(init_filename),
		(const char __user *const __user *)argv_init,
		(const char __user *const __user *)envp_init);
}

static int try_to_run_init_process(const char *init_filename)
{
	int ret;

	ret = run_init_process(init_filename);

	if (ret && ret != -ENOENT) {
		pr_err("Starting init: %s exists but couldn't execute it (error %d)\n",
		       init_filename, ret);
	}

	return ret;
}

static noinline void __init kernel_init_freeable(void);

#if defined(CONFIG_STRICT_KERNEL_RWX) || defined(CONFIG_STRICT_MODULE_RWX)
bool rodata_enabled __ro_after_init = true;
static int __init set_debug_rodata(char *str)
{
	if (strtobool(str, &rodata_enabled))
		pr_warn("Invalid option string for rodata: '%s'\n", str);
	return 1;
}
__setup("rodata=", set_debug_rodata);
#endif

#ifdef CONFIG_STRICT_KERNEL_RWX
static void mark_readonly(void)
{
	if (rodata_enabled) {
		/*
		 * load_module() results in W+X mappings, which are cleaned up
		 * with call_rcu_sched().  Let's make sure that queued work is
		 * flushed so that we don't hit false positives looking for
		 * insecure pages which are W+X.
		 */
		rcu_barrier_sched();
		mark_rodata_ro();
		rodata_test();
	} else
		pr_info("Kernel memory protection disabled.\n");
}
#else
static inline void mark_readonly(void)
{
	pr_warn("This architecture does not have kernel memory protection.\n");
}
#endif

static int __ref kernel_init(void *unused)
{
	int ret;

	kernel_init_freeable();
	/* need to finish all async __init code before freeing the memory */
	async_synchronize_full();
	ftrace_free_init_mem();
	free_initmem();
	mark_readonly();

	/*
	 * Kernel mappings are now finalized - update the userspace page-table
	 * to finalize PTI.
	 */
	pti_finalize();

	system_state = SYSTEM_RUNNING;
	numa_default_policy();

	rcu_end_inkernel_boot();

	if (ramdisk_execute_command) {
		ret = run_init_process(ramdisk_execute_command);
		if (!ret)
			return 0;
		pr_err("Failed to execute %s (error %d)\n",
		       ramdisk_execute_command, ret);
	}

	/*
	 * We try each of these until one succeeds.
	 *
	 * The Bourne shell can be used instead of init if we are
	 * trying to recover a really broken machine.
	 */
	if (execute_command) {
		ret = run_init_process(execute_command);
		if (!ret)
			return 0;
		panic("Requested init %s failed (error %d).",
		      execute_command, ret);
	}
	if (!try_to_run_init_process("/sbin/init") ||
	    !try_to_run_init_process("/etc/init") ||
	    !try_to_run_init_process("/bin/init") ||
	    !try_to_run_init_process("/bin/sh"))
		return 0;

	panic("No working init found.  Try passing init= option to kernel. "
	      "See Linux Documentation/admin-guide/init.rst for guidance.");
}

static noinline void __init kernel_init_freeable(void)
{
	/*
	 * Wait until kthreadd is all set-up.
	 */
	wait_for_completion(&kthreadd_done);

	/* Now the scheduler is fully set up and can do blocking allocations */
	gfp_allowed_mask = __GFP_BITS_MASK;

	/*
	 * init can allocate pages on any node
	 */
	set_mems_allowed(node_states[N_MEMORY]);

	cad_pid = get_pid(task_pid(current));

	smp_prepare_cpus(setup_max_cpus);

	workqueue_init();

	init_mm_internals();

	do_pre_smp_initcalls();
	lockup_detector_init();

	smp_init();
	sched_init_smp();

	page_alloc_init_late();
	/* Initialize page ext after all struct pages are initialized. */
	page_ext_init();

	do_basic_setup();

	/* Open the /dev/console on the rootfs, this should never fail */
	if (ksys_open((const char __user *) "/dev/console", O_RDWR, 0) < 0)
		pr_err("Warning: unable to open an initial console.\n");

	(void) ksys_dup(0);
	(void) ksys_dup(0);
	/*
	 * check if there is an early userspace init.  If yes, let it do all
	 * the work
	 */

	if (!ramdisk_execute_command)
		ramdisk_execute_command = "/init";

	if (ksys_access((const char __user *)
			ramdisk_execute_command, 0) != 0) {
		ramdisk_execute_command = NULL;
		prepare_namespace();
	}

	/*
	 * Ok, we have completed the initial bootup, and
	 * we're essentially up and running. Get rid of the
	 * initmem segments and start the user-mode stuff..
	 *
	 * rootfs is available now, try loading the public keys
	 * and default modules
	 */

	integrity_load_keys();
	load_default_modules();
}

/*
 * Z01R bringup: the console log stops dead at 12.388 s with no panic and no
 * hung-task report, so either the kernel is still scheduling and only the
 * console is stuck, or the whole machine is gone.  A heartbeat thread tells
 * those apart, and a periodic dump that steals the console lock gets stacks
 * out even when a frozen task is holding it.
 */
#define Z01R_HB_PERIOD_MS	2000
#define Z01R_HB_DUMP_SECS	15

/*
 * trigger_all_cpu_backtrace() is a no-op on arm64 in this tree -- the arch
 * does not define arch_trigger_cpumask_backtrace, so the header falls through
 * to "return false".  Send the IPIs ourselves instead, with one
 * call_single_data per target CPU so a CPU that never answers leaves only its
 * own csd locked: the next dump skips it instead of spinning in csd_lock() on
 * the caller's shared csd_data (which is what smp_call_function_single() with
 * wait = 0 uses).
 */
static cpumask_t z01r_hb_seen;
static cpumask_t z01r_hb_silent;
static bool z01r_hb_dump_stop;
static call_single_data_t z01r_hb_csd[NR_CPUS];

static void z01r_hb_dump_one(void *info)
{
	int cpu = smp_processor_id();

	cpumask_set_cpu(cpu, &z01r_hb_seen);
	pr_info("z01r-hb: cpu%d preempt %08x irqs %d\n", cpu,
		preempt_count(), irqs_disabled());
	dump_stack();
}

static bool z01r_hb_dump(void)
{
	cpumask_t silent;
	unsigned int cpu;

	cpumask_clear(&z01r_hb_seen);
	smp_mb();

	pr_info("z01r-hb: dump begin %lld\n", ktime_get_boottime_seconds());

	bust_spinlocks(1);

	for_each_online_cpu(cpu) {
		call_single_data_t *csd = &z01r_hb_csd[cpu];

		if (cpu == smp_processor_id())
			continue;
		/*
		 * CSD_FLAG_LOCK (0x01 in kernel/smp.c) stays set until the
		 * target runs the call; a locked csd means that CPU never
		 * answered an earlier dump.
		 */
		if (READ_ONCE(csd->flags) & 0x01)
			continue;
		smp_call_function_single_async(cpu, csd);
	}

	cpumask_set_cpu(smp_processor_id(), &z01r_hb_seen);
	pr_info("z01r-hb: cpu%d\n", smp_processor_id());
	dump_stack();

	show_state_filter(TASK_UNINTERRUPTIBLE);

	kernfs_dump_owner();

	bust_spinlocks(0);

	/* Give the IPIs a moment to land, then name the ones that did not. */
	msleep(500);

	cpumask_andnot(&silent, cpu_online_mask, &z01r_hb_seen);
	cpumask_copy(&z01r_hb_silent, &silent);
	pr_emerg("z01r-hb: silent cpus %*pbl\n", cpumask_pr_args(&silent));

	return !cpumask_empty(&silent);
}

/*
 * The beat also goes straight into a ramoops zone, bypassing printk and the
 * logbuf lock entirely.  The console zone and pmsg both stop at the same
 * instant on this device, so a beat that only exists in printk cannot tell a
 * wedged printk apart from a dead SoC; this one can.  Console zone first
 * because that is the record that survives a reset; the oops record is only
 * rewritten by a kmsg_dump, so a raw write there is lost.
 */
static void z01r_hb_raw(time64_t now)
{
	char buf[64];
	int n = snprintf(buf, sizeof(buf), "z01r-hb-raw %lld jiffies %lu\n",
			 now, jiffies);

	if (n <= 0)
		return;

	n = min_t(int, n, sizeof(buf) - 1);
	if (ramoops_write_raw(RAMOOPS_RAW_CONSOLE, buf, n) != -EBUSY)
		return;

	ramoops_write_raw(RAMOOPS_RAW_DMESG, "console-locked ", 15);
	ramoops_write_raw(RAMOOPS_RAW_DMESG, buf, n);
}

static int z01r_hb_thread(void *unused)
{
	unsigned long last_dump;
	time64_t now;

	now = ktime_get_boottime_seconds();
	last_dump = now - Z01R_HB_DUMP_SECS;

	while (!kthread_should_stop()) {
		now = ktime_get_boottime_seconds();
		z01r_hb_raw(now);
		/*
		 * Repeat the silent set on every beat once it is known: the
		 * console zone is a 256 KB ring and scm_diag is chatty, so a
		 * single line printed once can be pushed out before anyone
		 * reads it.
		 */
		if (z01r_hb_dump_stop)
			pr_emerg("z01r-hb %lld silent %*pbl\n", now,
				 cpumask_pr_args(&z01r_hb_silent));
		else
			pr_info("z01r-hb %lld\n", now);

		if (now - last_dump >= Z01R_HB_DUMP_SECS &&
		    !z01r_hb_dump_stop) {
			last_dump = now;
			if (z01r_hb_dump())
				z01r_hb_dump_stop = true;
		}

		msleep(Z01R_HB_PERIOD_MS);
	}

	return 0;
}

static int __init z01r_hb_init(void)
{
	struct task_struct *t;
	unsigned int cpu;

	for_each_possible_cpu(cpu) {
		z01r_hb_csd[cpu].func = z01r_hb_dump_one;
		z01r_hb_csd[cpu].info = NULL;
	}

	t = kthread_run(z01r_hb_thread, NULL, "z01r-hb");
	if (IS_ERR(t))
		return PTR_ERR(t);

	return 0;
}
late_initcall(z01r_hb_init);

/*
 * Z01R bringup: Marc cannot see the display, so a panic has to land in a
 * recovery with adb instead of waiting for someone to catch it.  Two stages:
 * the panic path drops a marker somewhere that survives a warm reset, and the
 * next boot turns that marker into boot-recovery in the misc partition.
 *
 * The marker lives in IMEM at 0x146bfe00, which is inside the 4 KB
 * qcom,msm-imem window and clear of every sub-node the DT declares (the
 * highest, pil@94c, ends at 0xa14).  IMEM is SRAM that survives a reset --
 * that is why restart_reason lives there -- and it is not part of the ramoops
 * region, which the 1 MB console zone now fills completely.
 */
#define Z01R_PANIC_MARKER_PHYS	0x146bfe00UL
#define Z01R_PANIC_MARKER_SIZE	0x10UL
#define Z01R_PANIC_MAGIC	0x5a303152	/* "Z01R" */

struct z01r_bootloader_message {
	char command[32];
	char status[32];
	char recovery[768];
	char stage[32];
	char reserved[1184];
};

static void __iomem *z01r_panic_marker;

static int z01r_panic_notifier(struct notifier_block *nb,
			       unsigned long event, void *ptr)
{
	if (!z01r_panic_marker)
		return NOTIFY_DONE;

	writel(Z01R_PANIC_MAGIC, z01r_panic_marker);
	writel((u32)ktime_get_boottime_seconds(), z01r_panic_marker + 4);
	wmb();

	return NOTIFY_DONE;
}

static struct notifier_block z01r_panic_nb = {
	.notifier_call = z01r_panic_notifier,
};

static int __init z01r_panic_marker_init(void)
{
	z01r_panic_marker = ioremap(Z01R_PANIC_MARKER_PHYS,
				    Z01R_PANIC_MARKER_SIZE);
	if (!z01r_panic_marker) {
		pr_err("z01r-panic: cannot map the marker\n");
		return -ENOMEM;
	}

	atomic_notifier_chain_register(&panic_notifier_list, &z01r_panic_nb);

	return 0;
}
device_initcall(z01r_panic_marker_init);

static int z01r_misc_match(struct device *dev, void *data)
{
	struct block_device **out = data;
	struct disk_part_iter piter;
	struct hd_struct *part;
	struct gendisk *disk;

	if (!dev->type || strcmp(dev->type->name, "disk"))
		return 0;

	disk = dev_to_disk(dev);
	disk_part_iter_init(&piter, disk, 0);
	while ((part = disk_part_iter_next(&piter))) {
		if (part->info &&
		    !strcmp((char *)part->info->volname, "misc")) {
			*out = blkdev_get_by_dev(part_devt(part),
					FMODE_READ | FMODE_WRITE, NULL);
			break;
		}
	}
	disk_part_iter_exit(&piter);

	return *out ? 1 : 0;
}

static int z01r_misc_write_recovery(void)
{
	struct z01r_bootloader_message msg;
	struct block_device *bdev = NULL;
	struct buffer_head *bh;
	int ret;

	class_for_each_device(&block_class, NULL, &bdev, z01r_misc_match);
	if (IS_ERR_OR_NULL(bdev))
		return -ENODEV;

	bh = __bread(bdev, 0, 4096);
	if (!bh) {
		ret = -EIO;
		goto out;
	}

	memset(&msg, 0, sizeof(msg));
	strlcpy(msg.command, "boot-recovery", sizeof(msg.command));
	memcpy(bh->b_data, &msg, sizeof(msg));
	mark_buffer_dirty(bh);
	sync_dirty_buffer(bh);
	brelse(bh);
	ret = 0;

out:
	blkdev_put(bdev, FMODE_READ | FMODE_WRITE);
	return ret;
}

static int z01r_recovery_tries;

static void z01r_recovery_work(struct work_struct *work)
{
	if (!z01r_misc_write_recovery()) {
		pr_emerg("z01r-panic: previous boot panicked, rebooting to recovery\n");
		msleep(1000);
		kernel_restart(NULL);
		return;
	}

	if (++z01r_recovery_tries < 40)
		schedule_delayed_work(to_delayed_work(work),
				      msecs_to_jiffies(250));
	else
		pr_err("z01r-panic: no misc partition, cannot reboot to recovery\n");
}

static DECLARE_DELAYED_WORK(z01r_recovery_dw, z01r_recovery_work);

static int __init z01r_recovery_check(void)
{
	if (!z01r_panic_marker)
		return 0;

	if (readl(z01r_panic_marker) != Z01R_PANIC_MAGIC)
		return 0;

	pr_emerg("z01r-panic: marker from a previous boot at %u s\n",
		 readl(z01r_panic_marker + 4));

	/* Clear it first, so a failure below cannot loop forever. */
	writel(0, z01r_panic_marker);
	wmb();

	schedule_delayed_work(&z01r_recovery_dw, 0);

	return 0;
}
late_initcall_sync(z01r_recovery_check);
