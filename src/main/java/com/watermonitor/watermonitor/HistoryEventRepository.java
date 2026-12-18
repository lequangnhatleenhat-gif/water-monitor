package com.watermonitor.watermonitor;

import org.springframework.data.jpa.repository.JpaRepository;
import java.util.List;

public interface HistoryEventRepository extends JpaRepository<HistoryEventEntity, Long> {
    List<HistoryEventEntity> findTop200ByOrderByIdDesc();
}
