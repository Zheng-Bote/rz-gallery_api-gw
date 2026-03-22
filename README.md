# gateway

API Gateway and Dispatcher for the **rz-gallery** ecosystem.

## Architecture

### Bounded Context
The `gateway` acts as the single public entry point (Edge Service) for the system. Its boundaries encompass request routing, protocol translation (HTTP proxying), and centralized security (JWT validation & RBAC). It does not hold business state but mediates access to it.

### Interfaces
| Interface | Type | Description |
|-----------|------|-------------|
| Public API | HTTP | Port 8080. Entry point for all client requests. |
| Auth Upstream | HTTP | Proxy to `auth_svc` for `/api/v1/auth/*`. |
| Notify Upstream | HTTP | Proxy to `notify_svc` for `/api/v1/notify/*`. |
| Logging Upstream | HTTP | Proxy to `log_svc` for `/api/v1/logs/*`. |
| Permissions DB | SQL | PostgreSQL connection for RBAC role/permission checks. |

### Component Diagram
```mermaid
graph TD
    Client[Web/Mobile/Desktop Client] -- HTTP + JWT --> GW[Gateway]
    GW -- Validate JWT --> JWT[JWT Lib]
    GW -- Check RBAC --> DB[(PostgreSQL)]
    GW -- Proxy --> Auth[Auth Service]
    GW -- Proxy --> Notify[Notify Service]
    GW -- Proxy --> Log[Log Service]
```

## Deployment View
The gateway is typically deployed as a containerized executable. It scales horizontally behind a load balancer if needed, as it is stateless.

## Build
```bash
cmake -S . -B build
cmake --build build
```
