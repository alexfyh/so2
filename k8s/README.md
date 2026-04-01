# eop-server Kubernetes manifests

## Files

| File | Purpose |
|---|---|
| `configmap.yaml` | Runtime configuration (env vars) |
| `deployment.yaml` | Deployment with liveness + readiness probes |
| `service.yaml` | ClusterIP Service exposing TCP port 9026 |

## Image registry and tagging

Build and tag the image before deploying:

```bash
# From the repository root
docker build -f docker/server/Dockerfile -t eop-server:latest .
```

For a real cluster, push to a registry accessible from your nodes:

```bash
docker tag eop-server:latest <registry>/eop-server:<git-sha>
docker push <registry>/eop-server:<git-sha>
# Then update image: in deployment.yaml accordingly
```

## Deploy

```bash
kubectl apply -f k8s/configmap.yaml
kubectl apply -f k8s/service.yaml
kubectl apply -f k8s/deployment.yaml
kubectl rollout status deployment/eop-server
```

## Configuration

All runtime parameters are injected as environment variables in `deployment.yaml`:

| Variable | Default | Description |
|---|---|---|
| `EOP_PORT` | `9026` | TCP port the server listens on |
| `EOP_IDLE_TIMEOUT` | `30` | Idle connection timeout (seconds) |
| `EOP_MAX_CLIENTS` | `1024` | Maximum concurrent connections |

## Health probes

- **Liveness** — TCP socket to `EOP_PORT` every 10 s, `failureThreshold: 3`.
  Kubernetes restarts the container if the server stops accepting connections.
- **Readiness** — TCP socket to `EOP_PORT`. The Pod is held `NotReady` until the
  server is up, preventing traffic from reaching it during startup.

## Verify after deploy

```bash
# Watch pod come up
kubectl get pod -l app=eop-server -w

# Port-forward and connect
kubectl port-forward svc/eop-server 9026:9026
nc localhost 9026
```

## Integration test (AC7)

```bash
./tests/k8s/restart_cycle.sh [namespace]
```

Runs the full crash → restart → reconnect cycle and exits 0 on success.
