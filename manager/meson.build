sources = [
    'group.cpp',
    'led-main.cpp',
    'manager.cpp',
    'serialize.cpp',
    'json-parser.cpp',
    'json-config.cpp',
    '../utils.cpp',
    'config-validator.cpp',
    'lamptest/lamptest.cpp',
]

conf_data.set_quoted(
    'LAMP_TEST_OBJECT',
    '/xyz/openbmc_project/led/groups/lamp_test',
)
conf_data.set_quoted(
    'HOST_LAMP_TEST_OBJECT',
    '/xyz/openbmc_project/led/groups/host_lamp_test',
)
conf_data.set_quoted(
    'LAMP_TEST_LED_OVERRIDES_JSON',
    '/usr/share/phosphor-led-manager/lamp-test-led-overrides.json',
)
conf_data.set('LAMP_TEST_TIMEOUT_IN_SECS', 240)

executable(
    'phosphor-ledmanager',
    sources,
    include_directories: ['..'],
    dependencies: deps,
    install: true,
    install_dir: get_option('libexecdir') / 'phosphor-led-manager',
)
