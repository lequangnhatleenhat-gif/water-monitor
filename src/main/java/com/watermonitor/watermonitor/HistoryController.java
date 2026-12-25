package com.watermonitor.watermonitor;

import org.springframework.http.HttpStatus;
import org.springframework.web.bind.annotation.*;
import org.springframework.web.server.ResponseStatusException;
import java.time.LocalDateTime;
import java.time.ZoneId;
import java.time.format.DateTimeFormatter;
import java.util.List;
import java.util.Locale;

@RestController
@RequestMapping("/api")
public class HistoryController {
    private static final long CONNECTION_TIMEOUT_MS = 30_000;
    private static final long MANUAL_DURATION_MS = 120_000;
    private final HistoryEventRepository historyRepo;
    private final ControlSettingsRepository settingsRepo;
    private final AlertEmailService emailService;
    private String lastStatus = "";
    private long lastSeenMillis;
    private String currentStatus = "SAFE";
    private double currentWaterLevel;
    private boolean waterSensorOk;
    private boolean tiltSensorOk;
    private Boolean pumpRunning;
    private double tiltX;
    private double tiltY;
    private long appliedRevision = -1;
    private Boolean actualBuzzerEnabled;
    private final DateTimeFormatter formatter = DateTimeFormatter.ofPattern("dd/MM/yyyy HH:mm:ss");

    public HistoryController(HistoryEventRepository historyRepo, ControlSettingsRepository settingsRepo, AlertEmailService emailService) {
        this.historyRepo = historyRepo;
        this.settingsRepo = settingsRepo;
        this.emailService = emailService;
        this.lastStatus = historyRepo.findFirstByOrderByIdDesc().map(HistoryEventEntity::getStatus).orElse("");
        if (!settingsRepo.existsById(1L)) settingsRepo.saveAndFlush(new ControlSettings());
    }

    public record StatusRequest(String status, Double waterLevel, Boolean waterSensorOk,
        Boolean tiltSensorOk, Boolean pumpRunning, Double tiltX, Double tiltY, Long appliedRevision,
        Boolean buzzerEnabled) {}
    public record StatusResponse(boolean connected, String status, double waterLevel,
        boolean waterSensorOk, boolean tiltSensorOk, Boolean pumpRunning, double tiltX, double tiltY,
        String pumpMode, double waterThreshold, double tiltThreshold, long revision,
        long appliedRevision, boolean controlPending, long manualUntilMillis,
        boolean buzzerEnabled, Boolean actualBuzzerEnabled) {}
    public record ControlRequest(String pumpMode, Double waterThreshold, Double tiltThreshold, Boolean buzzerEnabled) {}
    public record ControlResponse(String pumpMode, double waterThreshold, double tiltThreshold,
        long revision, long manualRemainingMs, boolean buzzerEnabled) {}
    public record HistoryEvent(String time, String status, String message) {}

    private ControlSettings settings() {
        ControlSettings s = settingsRepo.findById(1L).orElseThrow();
        if (!"AUTO".equals(s.pumpMode) && System.currentTimeMillis() >= s.manualUntilMillis) {
            s.pumpMode = "AUTO";
            s.manualUntilMillis = 0;
            s.revision++;
            settingsRepo.saveAndFlush(s);
        }
        return s;
    }
    private boolean connected() {
        return lastSeenMillis > 0 && System.currentTimeMillis() - lastSeenMillis < CONNECTION_TIMEOUT_MS;
    }
    private ControlResponse command(ControlSettings s) {
        return new ControlResponse(s.pumpMode, s.waterThreshold, s.tiltThreshold, s.revision,
            Math.max(0, s.manualUntilMillis - System.currentTimeMillis()), !Boolean.FALSE.equals(s.buzzerEnabled));
    }
    private void require(boolean condition, String message) {
        if (!condition) throw new ResponseStatusException(HttpStatus.BAD_REQUEST, message);
    }
    private boolean valid(Double n, double min, double max) {
        return n != null && Double.isFinite(n) && n >= min && n <= max;
    }

    @PostMapping("/status")
    public synchronized ControlResponse receiveStatus(@RequestBody StatusRequest r) {
        require(r != null && r.status() != null, "Missing status");
        String status = r.status().toUpperCase(Locale.ROOT);
        require(List.of("SAFE", "FLOOD", "LANDSLIDE", "BOTH").contains(status), "Invalid status");
        require(valid(r.waterLevel(), 0, 100), "Invalid waterLevel");
        require(r.waterSensorOk() != null && r.tiltSensorOk() != null && r.pumpRunning() != null,
            "Sensor health and actual relay state are required");
        require(valid(r.tiltX(), -180, 180) && valid(r.tiltY(), -180, 180), "Invalid tilt");
        ControlSettings s = settings();
        require(r.appliedRevision() != null && r.appliedRevision() >= -1 && r.appliedRevision() <= s.revision,
            "Invalid appliedRevision");
        if (!status.equals(lastStatus)) {
            String message = switch (status) {
                case "FLOOD" -> "Ngập";
                case "LANDSLIDE" -> "Sạt lở";
                case "BOTH" -> "Ngập và sạt lở";
                default -> "An toàn";
            };
            var event = historyRepo.saveAndFlush(new HistoryEventEntity(
                LocalDateTime.now(ZoneId.of("Asia/Ho_Chi_Minh")).format(formatter), status, message));
            lastStatus = status;
            try {
                emailService.enqueue(event, r.waterLevel(), r.tiltX(), r.tiltY());
            } catch (RuntimeException error) {
                org.slf4j.LoggerFactory.getLogger(HistoryController.class)
                    .warn("Could not queue email for event {}", event.getId());
            }
        }
        currentStatus = status;
        currentWaterLevel = r.waterLevel();
        waterSensorOk = r.waterSensorOk();
        tiltSensorOk = r.tiltSensorOk();
        pumpRunning = r.pumpRunning();
        tiltX = r.tiltX();
        tiltY = r.tiltY();
        appliedRevision = r.appliedRevision();
        actualBuzzerEnabled = r.buzzerEnabled();
        lastSeenMillis = System.currentTimeMillis();
        return command(s);
    }

    @GetMapping("/status")
    public synchronized StatusResponse getStatus() {
        ControlSettings s = settings();
        boolean online = connected();
        return new StatusResponse(online, currentStatus, currentWaterLevel,
            waterSensorOk, tiltSensorOk, online ? pumpRunning : null, tiltX, tiltY,
            s.pumpMode, s.waterThreshold, s.tiltThreshold, s.revision, appliedRevision,
            !online || appliedRevision != s.revision, s.manualUntilMillis,
            !Boolean.FALSE.equals(s.buzzerEnabled), online ? actualBuzzerEnabled : null);
    }
    @GetMapping("/control")
    public synchronized ControlResponse getControl() { return command(settings()); }

    @PostMapping("/control")
    public synchronized ControlResponse updateControl(@RequestBody ControlRequest r) {
        require(r != null && (r.pumpMode() != null || r.waterThreshold() != null || r.tiltThreshold() != null || r.buzzerEnabled() != null), "Empty control");
        String mode = r.pumpMode() == null ? null : r.pumpMode().toUpperCase(Locale.ROOT);
        require(mode == null || List.of("AUTO", "ON", "OFF").contains(mode), "Invalid pumpMode");
        require(r.waterThreshold() == null || valid(r.waterThreshold(), 10, 95), "Water threshold must be 10..95");
        require(r.tiltThreshold() == null || valid(r.tiltThreshold(), 1, 45), "Tilt threshold must be 1..45");
        if ("ON".equals(mode) && (!connected() || !waterSensorOk)) {
            throw new ResponseStatusException(HttpStatus.CONFLICT, "ESP32 offline or water sensor unavailable");
        }
        ControlSettings s = settings();
        if (mode != null) {
            s.pumpMode = mode;
            s.manualUntilMillis = "AUTO".equals(mode) ? 0 : System.currentTimeMillis() + MANUAL_DURATION_MS;
        }
        if (r.waterThreshold() != null) s.waterThreshold = r.waterThreshold();
        if (r.tiltThreshold() != null) s.tiltThreshold = r.tiltThreshold();
        if (r.buzzerEnabled() != null) s.buzzerEnabled = r.buzzerEnabled();
        s.revision++;
        settingsRepo.saveAndFlush(s);
        return command(s);
    }
    @GetMapping("/history")
    public List<HistoryEvent> getHistory() {
        return historyRepo.findTop200ByOrderByIdDesc().stream()
            .map(e -> new HistoryEvent(e.getTime(), e.getStatus(), e.getMessage())).toList();
    }
    @GetMapping("/health")
    public java.util.Map<String, String> health() {
        settingsRepo.count();
        return java.util.Map.of("status", "UP", "protocol", "2");
    }
    @GetMapping("/notifications/status")
    public java.util.Map<String, Boolean> notificationStatus() {
        return java.util.Map.of("emailConfigured", emailService.configured());
    }
}
