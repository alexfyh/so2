# eop-server Docker

## Build

Run from the **repository root**:

```bash
docker build -f docker/server/Dockerfile -t eop-server .
```

## Run

```bash
docker run --rm -p 9026:9026 eop-server
```

### Custom port

```bash
docker run --rm \
  -e EOP_PORT=8080 \
  -p 8080:8080 \
  eop-server
```

### All environment variables

| Variable          | Default | Description                          |
| ----------------- | ------- | ------------------------------------ |
| `EOP_PORT`        | `9026`  | TCP port the server listens on       |
| `EOP_MAX_CLIENTS` | `1024`  | Maximum concurrent connections       |
| `EOP_IDLE_TIMEOUT`| `30`    | Idle timeout in seconds              |

## Test

```bash
nc localhost 9026
```
