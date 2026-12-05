# Doctor JSON Contract

本文档主要定义 CamCore 诊断命令输出的 JSON 字段，并说明各探测项的状态、证据和复查条件。

`camcore doctor --json` returns a versioned JSON document. Schema version `1`
contains `schema_version`, `camcore_version`, and a `probes` object. The required
probe names are `os`, `kernel`, `cpu`, `camera`, `gstreamer`, and `mpp`.

## Probe Fields

Every probe object contains these required fields:

| Field | Type | Meaning |
| --- | --- | --- |
| `status` | string | One of `verified`, `unsupported`, or `unknown` |
| `summary` | string | A non-empty human-readable result summary |
| `evidence` | array | Evidence produced by the current probe run |
| `reason` | string | A non-empty machine-readable reason code |

`recheck_after` is an optional string. It records when an important unknown
result should be checked again. Its presence does not create another status:
the probe remains `status: unknown`.

The initial, not-yet-implemented probe shape is:

```json
{
  "status": "unknown",
  "summary": "probe not completed",
  "evidence": [],
  "reason": "not_implemented"
}
```

Additional fields may be added in a backward-compatible way. Removing or
renaming a required field, changing its type, or adding a probe status value
requires an intentional schema version change and corresponding test updates.

## Status Semantics

| Status | Meaning | Insufficient evidence |
| --- | --- | --- |
| `verified` | The probe ran and met its explicitly defined success conditions. | A plausible filename or a previous successful run |
| `unsupported` | Sufficient evidence proves the current environment does not support the capability. | A missing command, insufficient permissions, or one timeout |
| `unknown` | The probe did not run, failed, produced insufficient evidence, or produced conflicting results. | An unknown result must not be presented as success or lack of support |

Each result describes the current probe run. Historical evidence alone cannot
promote a result to `verified`.

The pure status decision used by Doctor is covered by contract tests. Meeting
explicit success conditions maps to `verified`, and sufficient proof that the
current environment lacks the capability maps to `unsupported`. Not probing,
probe failure, insufficient or conflicting evidence, missing dependencies,
permission errors, timeouts, historical success alone, and plausible filenames
alone all map to `unknown`.
