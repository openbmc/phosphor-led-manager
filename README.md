# phosphor-led-manager

This project manages LED groups on dbus. Sometimes many LEDs must be driven
together to indicate some system state.

For example, there can be multiple identify LEDs. When the user wants to
identify the system, they should all light up together.

## Configuration

The configuration can happen via json.

### Configuration: LED Priority

Each LED can have "Priority" as "Blink", "Off" or "On". If this property is
defined, it should be defined on each instance of the LED in the config.

When multiple LED groups are asserted and contain the same LED, "Priority"
determines the state of the LED.

For example, Group 1 says LED1 should be "Blink", and Group 2 says it should be
"On". LED1 will then have the state declared in "Priority".

## Configuration: LED Group Priority

Using LED Priority is fine for simple configurations, but when group state needs
to always be consistent, Group Priority can be used to enforce the consistent
representation.

The Group `Priority` is optional and a higher priority means that when 2 groups
are asserted, the one with highest `Priority` will be represented consistently.
Meaning all its LEDs will have the state as per the configuration.

## Configuration Example with Group Priorities (JSON)

Here we prioritize the locating group above the fault group since locating may
be required to fix the fault.

So independent of the order that these groups are asserted, if both are
asserted, "sys_id" should be in "Blink" state.

The "unrelated" group will have the default group priority of 0.

```json
{
  "leds": [
    {
      "group": "enclosure_identify",
      "Priority": 2,
      "members": [
        {
          "Name": "sys_id",
          "Action": "Blink"
        },
        {
          "Name": "rear_id",
          "Action": "Blink"
        }
      ]
    },
    {
      "group": "fault",
      "Priority": 1,
      "members": [
        {
          "Name": "sys_id",
          "Action": "On"
        },
        {
          "Name": "fault",
          "Action": "On"
        }
      ]
    },
    {
      "group": "unrelated",
      "members": [
        {
          "Name": "rear_id",
          "Action": "On"
        }
      ]
    }
  ]
}
```

### Configuration Example (JSON)

This is our configuration file. It describes 2 LEDs for the
'_enclosure_identify_' group, with their respective states and duty cycles.

```json
{
  "leds": [
    {
      "group": "enclosure_identify",
      "members": [
        {
          "Name": "pca955x_front_sys_id0",
          "Action": "On",
          "DutyOn": 50,
          "Period": 0,
          "Priority": "Blink"
        },
        {
          "Name": "led_rear_enc_id0",
          "Action": "On",
          "DutyOn": 50,
          "Period": 0,
          "Priority": "Blink"
        }
      ]
    }
  ]
}
```

Then start the program with

```text
~# ./phosphor-led-manager --config example.json
```

## Dbus interface

When starting the program, our LED group shows up on dbus. Usually there will be
many more groups.

```text
$ busctl tree xyz.openbmc_project.LED.GroupManager
`- /xyz
  `- /xyz/openbmc_project
    `- /xyz/openbmc_project/led
      `- /xyz/openbmc_project/led/groups
        `- /xyz/openbmc_project/led/groups/enclosure_identify


$ busctl introspect xyz.openbmc_project.LED.GroupManager /xyz/openbmc_project/led/groups/enclosure_identify
NAME                                TYPE      SIGNATURE RESULT/VALUE FLAGS
...
xyz.openbmc_project.Led.Group       interface -         -            -
.Asserted                           property  b         false        emits-change writable
```

In the above output, the usual org.freedesktop.\* interfaces have been removed
to keep it readable.

We can now drive the entire group by setting it's 'Asserted' property on dbus.

```text
$ busctl set-property \
xyz.openbmc_project.LED.GroupManager \
/xyz/openbmc_project/led/groups/enclosure_identify \
xyz.openbmc_project.Led.Group Asserted b true
```

The program can then use the _xyz.openbmc_project.Led.Physical_ dbus interface
exposed by _phosphor-led-sysfs_ to set each LED state.

## Configuration: Associations

An LED group can declare `xyz.openbmc_project.Association.Definitions` entries
that associate the group with an inventory object. This is the standard OpenBMC
mechanism used by bmcweb to discover and drive the correct LEDs for
LocationIndicatorActive properties in Redfish.

Associations are declared in the JSON config using the `"associations"` array on
a group entry. Each element is an `(forward, reverse, endpoint)` tuple.
`"forward"` and `"reverse"` default to `"identified_by"` and `"identifying"`
respectively. `"endpoint"` is the Dbus path of the inventory object the group
identifies.

### Example: single literal endpoint

`"endpoint"` may be an absolute or relative path. If it is a relative path it
will be prepended with `/xyz/openbmc_project/inventory/`.

```json
{
  "leds": [
    {
      "group": "enclosure_identify",
      "members": [
        { "Name": "front_id", "Action": "Blink", "DutyOn": 50, "Period": 1000 }
      ],
      "associations": [
        {
          "endpoint": "system/chassis"
        }
      ]
    }
  ]
}
```

Resolves to `/xyz/openbmc_project/inventory/system/chassis`.

## Configuration: `template_leds`

When multiple groups share the same structure with only a name varying (e.g.
per-fan or per-CPU identify groups), `"template_leds"` eliminates the
repetition. It is a top-level array of expansion entries that sit alongside
`"leds"`. Each entry declares one or more named variables and one or more group
templates. The parser expands each index across all variables and emits a normal
group for each index.

```json
{
    "leds": [ ... ],
    "template_leds": [
        {
            "vars": [ ... ],
            "groups": [ ... ]
        }
    ]
}
```

### Variable fields

Each element of `"vars"` declares one named variable:

| Field      | Required           | Description                                                           |
| ---------- | ------------------ | --------------------------------------------------------------------- |
| `"name"`   | yes                | Variable name; used as the token name in `${name}` substitutions      |
| `"base"`   | with `"count"`     | String prefix; values are produced by appending the index             |
| `"count"`  | with `"base"`      | Number of values to generate; must be a positive integer              |
| `"start"`  | no                 | Starting index (default `0`); first generated value is `base + start` |
| `"values"` | alt. to base/count | Explicit list of string values                                        |

Either `"values"` or (`"base"` + `"count"`) must be present on each variable;
specifying both is an error. Multiple variables in one entry are iterated
together by index; all arrays within an entry must have the same length.

### Variable declaration forms

**Generated sequence** - `"base"` + `"count"`, with optional `"start"` (default
0):

```json
{ "name": "fan", "base": "myfan", "count": 6 }
```

Produces `myfan0` through `myfan5`. With `"start": 1` produces `myfan1` through
`myfan6`.

**Explicit values list** - enumerate every value directly:

```json
{ "name": "cpu", "values": ["cpuA", "cpuB", "cpuC"] }
```

Both forms may be mixed within the same `"vars"` array, provided all resulting
arrays have the same length.

### Fields that accept `${varname}` tokens

- `[group]` - the group name
- `[members][Name]` - the physical LED name
- `[associations][endpoint]` - the inventory object path

### Example: multiple entries in `template_leds` combined with `leds`

```json
{
  "template_leds": [
    {
      "vars": [{ "name": "fan", "base": "fan", "count": 6 }],
      "groups": [
        {
          "group": "${fan}_fault",
          "members": [
            {
              "Name": "${fan}_pcaXXX",
              "Action": "On",
              "DutyOn": 50,
              "Period": 0,
              "Priority": "Blink"
            }
          ]
        },
        {
          "group": "${fan}_identify",
          "members": [
            {
              "Name": "${fan}_pcaXXX",
              "Action": "Blink",
              "DutyOn": 50,
              "Period": 1000,
              "Priority": "Blink"
            }
          ],
          "associations": [{ "endpoint": "system/chassis/motherboard/${fan}" }]
        }
      ]
    },
    {
      "vars": [
        { "name": "cpu", "base": "cpu", "count": 2 },
        { "name": "cpu_led", "base": "hw_led", "count": 2 }
      ],
      "groups": [
        {
          "group": "${cpu}_fault",
          "members": [
            {
              "Name": "${cpu_led}",
              "Action": "On",
              "DutyOn": 50,
              "Period": 0,
              "Priority": "Blink"
            }
          ]
        },
        {
          "group": "${cpu}_identify",
          "members": [
            {
              "Name": "${cpu_led}",
              "Action": "Blink",
              "DutyOn": 50,
              "Period": 1000,
              "Priority": "Blink"
            }
          ],
          "associations": [{ "endpoint": "system/chassis/motherboard/${cpu}" }]
        }
      ]
    }
  ],
  "leds": [
    { "group": "enclosure_identify", "members": ["..."] },
    { "group": "enclosure_fault", "members": ["..."] }
  ]
}
```

The two `template_leds` entries are processed independently - the fan entry
iterates 6 times (producing 12 groups) and the CPU entry iterates 2 times
(producing 4 groups). They share no variables and impose no constraints on each
other. The `"leds"` entries for enclosure-level groups that don't vary stay as
literal entries. The CPU entry uses two variables together because the group
name prefix (`cpu`) and the LED hardware name prefix (`hw_led`) differ - a
single variable cannot derive both.

## How to Build

```text
meson setup build
cd build
ninja
```
