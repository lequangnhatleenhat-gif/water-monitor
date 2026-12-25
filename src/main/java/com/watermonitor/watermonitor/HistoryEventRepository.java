package com.watermonitor.watermonitor;

import org.springframework.data.jpa.repository.JpaRepository;
import java.util.List;
import java.util.Optional;

public interface HistoryEventRepository extends JpaRepository<HistoryEventEntity, Long> {
    List<HistoryEventEntity> findTop200ByOrderByIdDesc();
    Optional<HistoryEventEntity> findFirstByOrderByIdDesc();
}
