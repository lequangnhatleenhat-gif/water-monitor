package com.watermonitor.watermonitor;

import org.springframework.web.bind.annotation.*;
import java.time.LocalDateTime;
import java.time.ZoneId;
import java.time.format.DateTimeFormatter;
import java.util.List;

@RestController
@RequestMapping("/api")
public class HistoryController {

    private static final long CONNECTION_TIMEOUT_MS = 30_000;

    private final HistoryEventRepository historyRepo;
    private String lastStatus = "";

    public HistoryController(HistoryEventRepository historyRepo) {
        this.historyRepo = historyRepo;
    }

    private long lastSeenMillis = 0;
    private String currentStatus = "SAFE";
    private double currentWaterLevel = 0;
    private boolean waterSensorOk = true;
    private boolean tiltSensorOk = true;
    private boolean pumpRunning = false;
    private double tiltX = 0;
    private double tiltY = 0;

    // Điều khiển & cấu hình ngưỡng từ Web/App
    private String pumpMode = "AUTO"; // AUTO | ON | OFF
    private double waterThreshold = 70.0;
    private double tiltThreshold = 5.0;

    private final DateTimeFormatter formatter =
            DateTimeFormatter.ofPattern("dd/MM/yyyy HH:mm:ss");

    public record StatusRequest(
            String status,
            Double waterLevel,
            Boolean waterSensorOk,
            Boolean tiltSensorOk,
            Boolean pumpRunning,
            Double tiltX,
            Double tiltY
    ) {}

    public record StatusResponse(
            boolean connected,
            String status,
            double waterLevel,
            boolean waterSensorOk,
            boolean tiltSensorOk,
            boolean pumpRunning,
            double tiltX,
            double tiltY,
            String pumpMode,
            double waterThreshold,
            double tiltThreshold
    ) {}

    public record ControlRequest(
            String pumpMode,
            Double waterThreshold,
            Double tiltThreshold
    ) {}

    public record ControlResponse(
            String pumpMode,
            double waterThreshold,
            double tiltThreshold
    ) {}

    public record HistoryEvent(
            String time,
            String status,
            String message
    ) {}

    @PostMapping("/status")
    public synchronized String receiveStatus(
            @RequestBody StatusRequest request) {

        if (request == null || request.status() == null) {
            return "Invalid status";
        }

        String status = request.status().toUpperCase();

        if (!status.equals("SAFE")
                && !status.equals("FLOOD")
                && !status.equals("LANDSLIDE")
                && !status.equals("BOTH")) {
            return "Unknown status";
        }

        lastSeenMillis = System.currentTimeMillis();
        currentStatus = status;
        currentWaterLevel = request.waterLevel() != null ? request.waterLevel() : 0;
        waterSensorOk = request.waterSensorOk() == null || request.waterSensorOk();
        tiltSensorOk = request.tiltSensorOk() == null || request.tiltSensorOk();
        tiltX = request.tiltX() != null ? request.tiltX() : 0;
        tiltY = request.tiltY() != null ? request.tiltY() : 0;
        if (request.pumpRunning() != null) {
            pumpRunning = request.pumpRunning();
        } else if ("ON".equals(pumpMode)) {
            pumpRunning = true;
        } else if ("OFF".equals(pumpMode)) {
            pumpRunning = false;
        } else {
            pumpRunning = currentWaterLevel > waterThreshold;
        }

        if (!status.equals(lastStatus)) {
            String message = switch (status) {
                case "SAFE" -> "An toàn";
                case "FLOOD" -> "Ngập";
                case "LANDSLIDE" -> "Sạt lở";
                case "BOTH" -> "Ngập và sạt lở";
                default -> status;
            };

            String time = LocalDateTime.now(
                    ZoneId.of("Asia/Ho_Chi_Minh")
            ).format(formatter);

            historyRepo.save(new HistoryEventEntity(time, status, message));
            lastStatus = status;
        }

        return "OK";
    }

    @GetMapping("/status")
    public synchronized StatusResponse getStatus() {
        boolean connected = lastSeenMillis > 0
                && System.currentTimeMillis() - lastSeenMillis < CONNECTION_TIMEOUT_MS;

        return new StatusResponse(
                connected,
                currentStatus,
                currentWaterLevel,
                waterSensorOk,
                tiltSensorOk,
                pumpRunning,
                tiltX,
                tiltY,
                pumpMode,
                waterThreshold,
                tiltThreshold
        );
    }

    @GetMapping("/control")
    public synchronized ControlResponse getControl() {
        return new ControlResponse(pumpMode, waterThreshold, tiltThreshold);
    }

    @PostMapping("/control")
    public synchronized ControlResponse updateControl(@RequestBody ControlRequest request) {
        if (request != null) {
            if (request.pumpMode() != null) {
                String mode = request.pumpMode().toUpperCase();
                if (mode.equals("AUTO") || mode.equals("ON") || mode.equals("OFF")) {
                    pumpMode = mode;
                    if (mode.equals("ON")) pumpRunning = true;
                    if (mode.equals("OFF")) pumpRunning = false;
                }
            }
            if (request.waterThreshold() != null) {
                waterThreshold = Math.max(10.0, Math.min(95.0, request.waterThreshold()));
            }
            if (request.tiltThreshold() != null) {
                tiltThreshold = Math.max(1.0, Math.min(45.0, request.tiltThreshold()));
            }
        }
        return new ControlResponse(pumpMode, waterThreshold, tiltThreshold);
    }

    @GetMapping("/history")
    public synchronized List<HistoryEvent> getHistory() {
        return historyRepo.findTop200ByOrderByIdDesc().stream()
                .map(e -> new HistoryEvent(e.getTime(), e.getStatus(), e.getMessage()))
                .toList();
    }
}
