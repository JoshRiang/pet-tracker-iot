# Dashboard

Static dashboard for the gateway. It reads `${apiBase}/api/pets` every three seconds and sends `FIND` commands to `${apiBase}/api/command`.

## Run locally

```bash
python3 -m http.server 8080 --directory website
```

Open `http://localhost:8080`, click the gear icon, and set the gateway address. If the gateway prints `192.168.1.20`, enter `http://192.168.1.20`. If mDNS resolves, `http://pet-tracker.local` works too.

## API

```http
GET /api/pets
```

```json
{
  "gateway": "WhereIsMyDoggie",
  "uptime_ms": 120000,
  "wifi": true,
  "radio": true,
  "pets": [
    {
      "id": "P1",
      "seq": 42,
      "fix": true,
      "lat": -6.36276,
      "lng": 106.82705,
      "sat": 8,
      "battery": 87,
      "hop": 0,
      "age_ms": 1200,
      "stale": false
    }
  ]
}
```

```http
POST /api/command
Content-Type: application/json

{"target":"P1","action":"FIND","n":5}
```

`action` can be `FIND`, `LED`, or `BUZZER`. The gateway repeats the command three times and returns `202` when it is queued.

## Notes

- The page is deliberately served over HTTP. Browsers block an HTTPS page from calling an HTTP gateway (mixed content), so use a local server or host the page inside the gateway network.
- No demo data is generated. If no collar is reporting, the dashboard stays empty.
