import sys

#Target name is <board>-<os>: the board is src/bsp/<board>, the OS is src/os/<os>,
#and target_<board>.py holds the board's link/output rules
fw_targets = [
	('stm32h743_nucleo', 'custom_rtos'),
	('stm32h743_nucleo', 'freertos'),
	('x86_64',           'pthread'),
]

#DEMO=<name> on the command line selects a startup experiment in main.c
demos = {
	'none':           None,
	'fault_undef':    'DEMO_FAULT_UNDEFINED_INSTRUCTION',
	'fault_invstate': 'DEMO_FAULT_INVALID_STATE',
	'fault_div0':     'DEMO_FAULT_DIVIDE_BY_ZERO',
	'fault_div0_task':'DEMO_FAULT_DIVIDE_BY_ZERO_IN_TASK',
	'fpu_tasks':      'DEMO_FPU_TASKS',
	'mco2':           'DEMO_MCO2_OUTPUT',
}
demo = ARGUMENTS.get('DEMO', 'none')
if demo not in demos:
	print('Unknown DEMO=' + demo + ', choose one of: ' + ', '.join(demos))
	Exit(2)
demo_define = demos[demo]
Export('demo_define')

for board, os_name in fw_targets:
	target_name = board + '-' + os_name
	Alias(target_name, 'build/scons/'+target_name+'/')
	print(target_name)
	SConscript('target_'+board+'.py',
		variant_dir='build/scons/'+target_name+'/',
		src_dir='src', duplicate=False,
		exports={'board': board, 'os_name': os_name, 'target_name': target_name})

run_script = Install('build/scons', 'run.sh')
AddPostAction(run_script, Chmod('$TARGET', 0o755))

Alias('libs', 'build/scons/libs/')

libs = [
	{
	"src_dir":"src/common",
	"lib":"common",
	"lib_type":"x86_64"
	},	
	{
	"src_dir":"src/common",
	"lib":"common",
	"lib_type":"stm32h743_nucleo"
	},	
	{
	"src_dir":"src/bsp/x86_64",
	"lib":"bsp",
	"lib_type":"x86_64"
	},	
	{
	"src_dir":"src/bsp/stm32h743_nucleo",
	"lib":"bsp",
	"lib_type":"stm32h743_nucleo"
	},	
	{
	"src_dir":"src/os/pthread",
	"lib":"os",
	"lib_type":"pthread"
	},
	{
	"src_dir":"src/os/freertos",
	"lib":"os",
	"lib_type":"freertos"
	},	
	{
	"src_dir":"src/os/custom_rtos",
	"lib":"os",
	"lib_type":"custom_rtos"
	}
]

for lib in libs:
	SConscript(lib['src_dir']+'/lib_'+lib['lib']+'_'+lib['lib_type']+'.py', 
		variant_dir='build/scons/libs/'+lib['lib']+'/'+lib['lib_type'],
		src_dir=lib['src_dir'], duplicate=False)



