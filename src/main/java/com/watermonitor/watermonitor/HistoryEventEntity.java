package com.watermonitor.watermonitor;

import jakarta.persistence.*;

@Entity
@Table(name = "history_events")
public class HistoryEventEntity {

    @Id
    @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;

    @Column(nullable = false, length = 32)
    private String time;

    @Column(nullable = false, length = 32)
    private String status;

    @Column(nullable = false, length = 128)
    private String message;

    public HistoryEventEntity() {}

    public HistoryEventEntity(String time, String status, String message) {
        this.time = time;
        this.status = status;
        this.message = message;
    }

    public Long getId() { return id; }
    public String getTime() { return time; }
    public String getStatus() { return status; }
    public String getMessage() { return message; }
}
