package com.watermonitor.watermonitor;

import com.sun.net.httpserver.HttpServer;
import org.junit.jupiter.api.Test;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.time.*;
import java.util.*;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicReference;
import static org.junit.jupiter.api.Assertions.*;
import static org.mockito.Mockito.*;

class AlertEmailServiceTests {
    static class TestClock extends Clock {
        long now = Instant.parse("2026-12-25T12:00:00Z").toEpochMilli();
        public ZoneId getZone() { return ZoneOffset.UTC; }
        public Clock withZone(ZoneId zone) { return this; }
        public Instant instant() { return Instant.ofEpochMilli(now); }
    }

    @Test void queuesAlertsRetriesWithSameKeyAndPreservesCooldownAcrossServiceRestart() throws Exception {
        var rows = new HashMap<Long, AlertMail>();
        var repo = mock(AlertMailRepository.class);
        when(repo.saveAndFlush(any())).thenAnswer(call -> {
            AlertMail mail = call.getArgument(0); rows.put(mail.id, mail); return mail;
        });
        when(repo.existsById(anyLong())).thenAnswer(call -> rows.containsKey(call.getArgument(0)));
        when(repo.countByCreatedAtGreaterThanEqual(anyLong())).thenAnswer(call ->
            rows.values().stream().filter(m -> m.createdAt >= (long)call.getArgument(0)).count());
        when(repo.findFirstByAlertStatusOrderByCreatedAtDesc(anyString())).thenAnswer(call ->
            rows.values().stream().filter(m -> m.alertStatus.equals(call.getArgument(0)))
                .max(Comparator.comparingLong(m -> m.createdAt)));
        when(repo.findFirstByFinishedFalseAndNextAttemptAtLessThanEqualOrderByCreatedAtAsc(anyLong())).thenAnswer(call ->
            rows.values().stream().filter(m -> !m.finished && m.nextAttemptAt <= (long)call.getArgument(0))
                .min(Comparator.comparingLong(m -> m.createdAt)));
        var clock = new TestClock();
        var code = new AtomicInteger(503);
        var requests = new AtomicInteger();
        var key = new AtomicReference<String>();
        var payload = new AtomicReference<String>();
        var server = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
        server.createContext("/emails", exchange -> {
            requests.incrementAndGet();
            String incomingKey = exchange.getRequestHeaders().getFirst("Idempotency-Key");
            if (key.get() != null) assertEquals(key.get(), incomingKey);
            key.set(incomingKey);
            assertEquals("Bearer test-api-key", exchange.getRequestHeaders().getFirst("Authorization"));
            payload.set(new String(exchange.getRequestBody().readAllBytes(), StandardCharsets.UTF_8));
            exchange.sendResponseHeaders(code.get(), -1);
            exchange.close();
        });
        server.start();
        try {
            var endpoint = URI.create("http://127.0.0.1:" + server.getAddress().getPort() + "/emails");
            var service = new AlertEmailService(repo,true,"test-api-key","owner@example.com","onboarding@resend.dev",endpoint,clock);
            var event = mock(HistoryEventEntity.class);
            when(event.getId()).thenReturn(42L);
            when(event.getStatus()).thenReturn("LANDSLIDE");
            when(event.getTime()).thenReturn("25/12/2026 19:00:00");
            when(event.getMessage()).thenReturn("Sạt lở");
            service.enqueue(event,12,8,-2);
            assertEquals(0, requests.get(), "Telemetry must not wait for email HTTP");
            assertEquals(1, rows.size());
            service.enqueue(event,12,8,-2);
            assertEquals(1, rows.size(), "Same event must not queue twice");
            service.deliverNext();
            assertFalse(rows.get(42L).finished);
            assertEquals(1, requests.get());
            service.deliverNext();
            assertEquals(1, requests.get(), "Backoff must be respected");
            clock.now += 30_001;
            code.set(200);
            var restarted = new AlertEmailService(repo,true,"test-api-key","owner@example.com","onboarding@resend.dev",endpoint,clock);
            restarted.deliverNext();
            assertTrue(rows.get(42L).finished);
            assertTrue(rows.get(42L).sentAt > 0);
            assertEquals(2, requests.get());
            assertEquals("water-monitor-alert/42", key.get());
            assertTrue(payload.get().contains("owner@example.com"));
            assertTrue(payload.get().contains("Sạt lở"));
            assertTrue(payload.get().contains("8.0"));
            restarted.deliverNext();
            assertEquals(2, requests.get(), "Accepted email must not send again");
            when(event.getId()).thenReturn(43L);
            restarted.enqueue(event,12,8,-2);
            assertEquals(1, rows.size(), "Cooldown must survive service restart");
            when(event.getStatus()).thenReturn("SAFE");
            restarted.enqueue(event,12,0,0);
            assertEquals(1, rows.size(), "Recovery is a web notification, not another email");
            var disabled = new AlertEmailService(repo,false,"test-api-key","owner@example.com","onboarding@resend.dev",endpoint,clock);
            assertFalse(disabled.configured());
            when(event.getStatus()).thenReturn("FLOOD");
            disabled.enqueue(event,80,0,0);
            assertEquals(1, rows.size());
            when(repo.countByCreatedAtGreaterThanEqual(anyLong())).thenReturn(20L);
            restarted.enqueue(event,80,0,0);
            assertEquals(1, rows.size(), "Daily cap must prevent more email jobs");
        } finally { server.stop(0); }
    }
}
