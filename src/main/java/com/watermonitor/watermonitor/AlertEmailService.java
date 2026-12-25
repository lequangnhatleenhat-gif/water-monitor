package com.watermonitor.watermonitor;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.scheduling.annotation.Scheduled;
import org.springframework.stereotype.Service;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import tools.jackson.databind.json.JsonMapper;
import java.net.URI;
import java.net.http.*;
import java.time.*;
import java.util.List;
import java.util.Map;

@Service
public class AlertEmailService {
    private static final Logger log = LoggerFactory.getLogger(AlertEmailService.class);
    private static final long COOLDOWN_MS = 10 * 60_000L;
    private final AlertMailRepository repository;
    private final String apiKey;
    private final String recipient;
    private final String sender;
    private final boolean enabled;
    private final URI endpoint;
    private final Clock clock;
    private final HttpClient http = HttpClient.newBuilder().connectTimeout(Duration.ofSeconds(5)).build();
    private final JsonMapper json = JsonMapper.builder().build();

    @Autowired
    public AlertEmailService(AlertMailRepository repository,
            @Value("${water.email.enabled:false}") boolean enabled,
            @Value("${water.email.api-key:}") String apiKey,
            @Value("${water.email.to:}") String recipient,
            @Value("${water.email.from:onboarding@resend.dev}") String sender) {
        this(repository, enabled, apiKey, recipient, sender, URI.create("https://api.resend.com/emails"), Clock.systemUTC());
    }

    AlertEmailService(AlertMailRepository repository, boolean enabled, String apiKey,
            String recipient, String sender, URI endpoint, Clock clock) {
        this.repository = repository;
        this.enabled = enabled;
        this.apiKey = apiKey;
        this.recipient = recipient;
        this.sender = sender;
        this.endpoint = endpoint;
        this.clock = clock;
    }

    public boolean configured() {
        return enabled && !apiKey.isBlank() && recipient.matches("[^\\s@<>]+@[^\\s@<>]+\\.[^\\s@<>]+")
            && !sender.isBlank() && !sender.contains("\n") && !sender.contains("\r");
    }

    // Persist before sending. HTTP runs on the scheduler, never inside ESP32's request.
    public synchronized void enqueue(HistoryEventEntity event, double water, double tiltX, double tiltY) {
        if (!configured() || !List.of("FLOOD", "LANDSLIDE", "BOTH").contains(event.getStatus())) return;
        if (repository.existsById(event.getId())) return;
        long now = clock.millis();
        long dayStart = clock.instant().atZone(ZoneOffset.UTC).toLocalDate().atStartOfDay(ZoneOffset.UTC).toInstant().toEpochMilli();
        // At most 20 emails/day from this app, including queued events and failed deliveries.
        if (repository.countByCreatedAtGreaterThanEqual(dayStart) >= 20) return;
        var recent = repository.findFirstByAlertStatusOrderByCreatedAtDesc(event.getStatus());
        if (recent.isPresent() && now - recent.get().createdAt < COOLDOWN_MS) return;
        AlertMail mail = new AlertMail();
        mail.id = event.getId();
        mail.alertStatus = event.getStatus();
        mail.eventTime = event.getTime();
        mail.createdAt = now;
        mail.nextAttemptAt = now;
        mail.detail = "Water Monitor: " + event.getMessage() + "\nThời gian (Việt Nam): " + event.getTime()
            + "\nMực nước: " + Math.round(water) + "%\nGóc nghiêng X: " + Math.round(tiltX * 10) / 10.0
            + "°, Y: " + Math.round(tiltY * 10) / 10.0 + "°\n\nMở bảng giám sát: https://water-monitor-cgci.onrender.com/"
            + "\nVui lòng kiểm tra thiết bị và tình hình thực tế.";
        repository.saveAndFlush(mail);
    }

    @Scheduled(fixedDelay = 5000)
    public void deliverNext() {
        if (!configured()) return;
        var pending = repository.findFirstByFinishedFalseAndNextAttemptAtLessThanEqualOrderByCreatedAtAsc(clock.millis());
        if (pending.isEmpty()) return;
        AlertMail mail = pending.get();
        if (clock.millis() - mail.createdAt > 60 * 60_000L) {
            mail.finished = true; // Do not deliver an obsolete alert hours later.
            repository.saveAndFlush(mail);
            return;
        }
        mail.attempts++;
        try {
            String title = switch (mail.alertStatus) {
                case "FLOOD" -> "Cảnh báo ngập lụt";
                case "LANDSLIDE" -> "Cảnh báo sạt lở";
                default -> "Cảnh báo ngập lụt và sạt lở";
            };
            String payload = json.writeValueAsString(Map.of("from", sender, "to", List.of(recipient),
                "subject", "[Water Monitor] " + title, "text", mail.detail));
            var request = HttpRequest.newBuilder(endpoint).timeout(Duration.ofSeconds(10))
                .header("Authorization", "Bearer " + apiKey).header("Content-Type", "application/json")
                .header("Idempotency-Key", "water-monitor-alert/" + mail.id)
                .POST(HttpRequest.BodyPublishers.ofString(payload)).build();
            var response = http.send(request, HttpResponse.BodyHandlers.discarding());
            if (response.statusCode() >= 200 && response.statusCode() < 300) {
                mail.sentAt = clock.millis();
                mail.finished = true;
                log.info("Alert email accepted by provider for event {}", mail.id);
            } else {
                // Permanent configuration errors require owner action, not continuous retries.
                mail.finished = response.statusCode() != 429 && response.statusCode() < 500;
                log.warn("Alert email event {} rejected: HTTP {}", mail.id, response.statusCode());
            }
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
        } catch (Exception error) {
            // Avoid printing request headers, credentials or addresses in logs.
            log.warn("Alert email event {} could not reach provider", mail.id);
        }
        mail.finished |= mail.attempts >= 5;
        mail.nextAttemptAt = clock.millis() + Math.min(600_000L, 30_000L << Math.min(mail.attempts - 1, 4));
        repository.saveAndFlush(mail);
    }
}
