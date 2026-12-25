package com.watermonitor.watermonitor;

import org.junit.jupiter.api.Test;
import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.boot.test.context.SpringBootTest;
import java.net.URI;
import java.net.http.*;
import static org.junit.jupiter.api.Assertions.*;

@SpringBootTest(webEnvironment = SpringBootTest.WebEnvironment.RANDOM_PORT)
class WaterMonitorApplicationTests {
    @Value("${local.server.port}") int port;
    @Autowired ControlSettingsRepository settings;
    @Autowired HistoryEventRepository history;
    @Autowired HistoryController controller;
    @Autowired AlertEmailService emailService;
    final HttpClient client = HttpClient.newHttpClient();
    static final String DEVICE = "test-device-key-01234567890123456789";

    HttpResponse<String> request(String method, String endpoint, String header, String key, String json) throws Exception {
        var builder = HttpRequest.newBuilder(URI.create("http://localhost:" + port + "/api/" + endpoint));
        if (header != null) builder.header(header, key);
        if (json != null) builder.header("Content-Type", "application/json");
        builder.method(method, json == null ? HttpRequest.BodyPublishers.noBody() : HttpRequest.BodyPublishers.ofString(json));
        return client.send(builder.build(), HttpResponse.BodyHandlers.ofString());
    }
    String sample(boolean pump, long revision) {
        return "{\"status\":\"SAFE\",\"waterLevel\":25,\"waterSensorOk\":true,\"tiltSensorOk\":true,\"pumpRunning\":" + pump + ",\"tiltX\":1.2,\"tiltY\":-0.5,\"appliedRevision\":" + revision + "}";
    }

    @Test void publicControlAndAuthenticatedTelemetryRoundTrip() throws Exception {
        assertEquals(401, request("POST","status",null,null,sample(false,-1)).statusCode());
        assertEquals(401, request("POST","status","X-Device-Key","wrong-key",sample(false,-1)).statusCode());
        assertEquals(409, request("POST","control",null,null,"{\"pumpMode\":\"ON\"}").statusCode());
        assertEquals(200, request("GET","control",null,null,null).statusCode());
        assertEquals(200, request("POST","status","X-Device-Key",DEVICE,sample(false,-1)).statusCode());
        assertEquals(400, request("POST","status","X-Device-Key",DEVICE,"{\"status\":\"INVALID\"}").statusCode());
        long before = settings.findById(1L).orElseThrow().revision;
        assertEquals(400, request("POST","control",null,null,"{\"pumpMode\":\"ON\",\"waterThreshold\":999}").statusCode());
        assertEquals(before, settings.findById(1L).orElseThrow().revision, "Invalid payload must be atomic");
        assertEquals(200, request("POST","control",null,null,"{\"pumpMode\":\"ON\",\"waterThreshold\":80,\"tiltThreshold\":7}").statusCode());
        var pending = controller.getStatus();
        assertFalse(pending.pumpRunning(), "Sending ON must not fabricate actual relay state");
        assertTrue(pending.controlPending());
        long revision = pending.revision();
        assertEquals(200, request("POST","status","X-Device-Key",DEVICE,sample(true,revision)).statusCode());
        assertTrue(controller.getStatus().pumpRunning());
        assertFalse(controller.getStatus().controlPending());
        assertEquals(1.2, controller.getStatus().tiltX());
        var restarted = new HistoryController(history,settings,emailService);
        assertEquals(80, restarted.getControl().waterThreshold());
        assertEquals(7, restarted.getControl().tiltThreshold());
        assertNull(restarted.getStatus().pumpRunning());
        assertFalse(restarted.getStatus().connected());
        assertThrows(org.springframework.web.server.ResponseStatusException.class, () -> restarted.updateControl(new HistoryController.ControlRequest("ON",null,null,null)));
        var manual = settings.findById(1L).orElseThrow();
        manual.manualUntilMillis = System.currentTimeMillis()-1;
        settings.saveAndFlush(manual);
        assertEquals("AUTO", controller.getControl().pumpMode(), "Manual commands expire");
        assertEquals(80, controller.getControl().waterThreshold());
        assertTrue(controller.getControl().buzzerEnabled(), "Coi mac dinh bat");
        assertNull(controller.getStatus().actualBuzzerEnabled(), "Firmware cu khong duoc gia lap xac nhan coi");
        assertEquals(200, request("POST","control",null,null,"{\"buzzerEnabled\":false}").statusCode());
        assertFalse(controller.getControl().buzzerEnabled());
        assertTrue(controller.getStatus().controlPending());
        long muteRevision = controller.getControl().revision();
        assertEquals(80, controller.getControl().waterThreshold(), "Tat coi khong thay doi nguong");
        String muted = sample(false,muteRevision).replace("}", ",\"buzzerEnabled\":false}");
        assertEquals(200, request("POST","status","X-Device-Key",DEVICE,muted).statusCode());
        assertEquals(Boolean.FALSE, controller.getStatus().actualBuzzerEnabled());
        assertFalse(controller.getStatus().controlPending());
        var afterMuteRestart = new HistoryController(history,settings,emailService);
        assertFalse(afterMuteRestart.getControl().buzzerEnabled(), "Cau hinh coi phai duoc luu qua khoi dong lai");
        assertNull(afterMuteRestart.getStatus().actualBuzzerEnabled());
        assertEquals(200, request("POST","control",null,null,"{\"buzzerEnabled\":true}").statusCode());
        long unmuteRevision = controller.getControl().revision();
        String unmuted = sample(false,unmuteRevision).replace("}", ",\"buzzerEnabled\":true}");
        assertEquals(200, request("POST","status","X-Device-Key",DEVICE,unmuted).statusCode());
        assertEquals(Boolean.TRUE, controller.getStatus().actualBuzzerEnabled());
        assertFalse(controller.getStatus().controlPending());
        assertEquals(400, request("POST","control",null,null,"{}").statusCode());
        assertEquals(200, request("GET","health",null,null,null).statusCode());
        assertEquals(200, request("GET","history",null,null,null).statusCode());
        var notificationStatus = request("GET","notifications/status",null,null,null);
        assertEquals(200, notificationStatus.statusCode());
        assertEquals("{\"emailConfigured\":false}", notificationStatus.body());
        assertEquals(405, request("POST","notifications/status",null,null,"{}").statusCode());
        assertTrue(history.count()>0);
    }
}
