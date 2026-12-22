// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use crate::error::AppCenterError;
use crate::package::backend::PackageBackend;
use crate::package::model::{
    BackendKind, BackendMutation, CancelToken, ProgressPhase, ProgressUpdate,
};
use crate::package::operation::{
    OperationEvent, OperationId, OperationSnapshot, OperationStatus, ProgressMode,
};
use std::collections::{HashMap, VecDeque};
use std::sync::mpsc::{self, Receiver, Sender};
use std::sync::{Arc, Mutex};
use std::thread;

const MAX_OP_LOG_LINES: usize = 300;

struct ManagedOp {
    snapshot: OperationSnapshot,
    cancel_token: CancelToken,
}

struct ManagerState {
    next_id: OperationId,
    ops: Vec<ManagedOp>,
    pending_queue: VecDeque<OperationId>,
}

enum WorkerSignal {
    Wake,
    Shutdown,
}

fn phase_to_status(phase: ProgressPhase) -> OperationStatus {
    match phase {
        ProgressPhase::Preparing => OperationStatus::Preparing,
        ProgressPhase::WaitingForAuthorization => OperationStatus::WaitingForAuthorization,
        ProgressPhase::Downloading => OperationStatus::Downloading,
        ProgressPhase::Installing => OperationStatus::Installing,
        ProgressPhase::Removing => OperationStatus::Removing,
        ProgressPhase::Updating => OperationStatus::Updating,
    }
}

fn push_bounded_log(logs: &mut Vec<String>, line: String) {
    if line.trim().is_empty() {
        return;
    }
    if logs.len() >= MAX_OP_LOG_LINES {
        logs.remove(0);
    }
    logs.push(line);
}

#[derive(Clone)]
pub struct OperationManager {
    state: Arc<Mutex<ManagerState>>,
    backends: Arc<HashMap<BackendKind, Arc<dyn PackageBackend>>>,
    worker_tx: Sender<WorkerSignal>,
    event_tx: Sender<OperationEvent>,
    worker_handle: Arc<Mutex<Option<thread::JoinHandle<()>>>>,
}

impl OperationManager {
    pub fn spawn(backends_list: Vec<Arc<dyn PackageBackend>>) -> (Self, Receiver<OperationEvent>) {
        let mut map = HashMap::new();
        for b in backends_list {
            map.insert(b.kind(), b);
        }
        let backends = Arc::new(map);
        let state = Arc::new(Mutex::new(ManagerState {
            next_id: 1,
            ops: Vec::new(),
            pending_queue: VecDeque::new(),
        }));
        let (worker_tx, worker_rx) = mpsc::channel::<WorkerSignal>();
        let (event_tx, event_rx) = mpsc::channel::<OperationEvent>();

        let state_worker = state.clone();
        let backends_worker = backends.clone();
        let event_worker = event_tx.clone();

        let join_handle = thread::spawn(move || {
            while let Ok(sig) = worker_rx.recv() {
                match sig {
                    WorkerSignal::Shutdown => break,
                    WorkerSignal::Wake => loop {
                        let next_job = {
                            let mut guard = state_worker.lock().unwrap_or_else(|e| e.into_inner());
                            let mut found = None;
                            while let Some(id) = guard.pending_queue.pop_front() {
                                if let Some(op) = guard.ops.iter_mut().find(|o| o.snapshot.id == id)
                                {
                                    if op.snapshot.status == OperationStatus::Pending {
                                        op.snapshot.status = OperationStatus::Preparing;
                                        op.snapshot.progress = ProgressMode::Indeterminate;
                                        op.snapshot.message =
                                            "Preparing package transaction...".to_string();
                                        op.snapshot.can_cancel = true;
                                        found = Some((
                                            id,
                                            op.snapshot.backend,
                                            op.snapshot.mutation.clone(),
                                            op.cancel_token.clone(),
                                            op.snapshot.clone(),
                                        ));
                                        break;
                                    }
                                }
                            }
                            found
                        };

                        let Some((id, bk_kind, mutation, cancel_tok, prep_snap)) = next_job else {
                            break;
                        };
                        let _ = event_worker.send(OperationEvent::Updated(prep_snap));

                        let Some(backend) = backends_worker.get(&bk_kind) else {
                            let mut guard = state_worker.lock().unwrap_or_else(|e| e.into_inner());
                            if let Some(op) = guard.ops.iter_mut().find(|o| o.snapshot.id == id) {
                                op.snapshot.status = OperationStatus::Failed;
                                op.snapshot.can_cancel = false;
                                let msg = format!(
                                    "Backend '{}' is unavailable.",
                                    bk_kind.display_label()
                                );
                                op.snapshot.message.clone_from(&msg);
                                op.snapshot.error = Some(msg);
                                let _ =
                                    event_worker.send(OperationEvent::Updated(op.snapshot.clone()));
                            }
                            continue;
                        };

                        let cancel_for_progress = cancel_tok.clone();
                        let res = backend.execute_mutation(
                            mutation,
                            &cancel_tok,
                            &mut |upd: ProgressUpdate| {
                                if !upd.can_cancel {
                                    cancel_for_progress.disallow_cancel();
                                }
                                let updated_snap =
                                    {
                                        let mut guard =
                                            state_worker.lock().unwrap_or_else(|e| e.into_inner());
                                        guard.ops.iter_mut().find(|o| o.snapshot.id == id).map(
                                            |op| {
                                                op.snapshot.status = phase_to_status(upd.phase);
                                                op.snapshot.progress = match upd.percent {
                                                    Some(p) => ProgressMode::Determinate(
                                                        p.clamp(0.0, 100.0),
                                                    ),
                                                    None => ProgressMode::Indeterminate,
                                                };
                                                op.snapshot.can_cancel = upd.can_cancel;
                                                if !upd.message.is_empty() {
                                                    op.snapshot.message.clone_from(&upd.message);
                                                    push_bounded_log(
                                                        &mut op.snapshot.log_lines,
                                                        upd.message.clone(),
                                                    );
                                                }
                                                op.snapshot.clone()
                                            },
                                        )
                                    };
                                if let Some(s) = updated_snap {
                                    let _ = event_worker.send(OperationEvent::Updated(s));
                                }
                            },
                        );

                        let final_snap = {
                            let mut guard = state_worker.lock().unwrap_or_else(|e| e.into_inner());
                            guard
                                .ops
                                .iter_mut()
                                .find(|o| o.snapshot.id == id)
                                .map(|op| {
                                    op.snapshot.can_cancel = false;
                                    match res {
                                        Ok(ref outcome) => {
                                            op.snapshot.status = OperationStatus::Completed;
                                            op.snapshot.progress = ProgressMode::Determinate(100.0);
                                            op.snapshot.message.clone_from(&outcome.summary);
                                            for l in &outcome.log_lines {
                                                push_bounded_log(
                                                    &mut op.snapshot.log_lines,
                                                    l.clone(),
                                                );
                                            }
                                        }
                                        Err(AppCenterError::Cancelled) => {
                                            op.snapshot.status = OperationStatus::Cancelled;
                                            op.snapshot.message =
                                                "Operation cancelled by user.".to_string();
                                        }
                                        Err(ref err) if cancel_tok.is_cancelled() => {
                                            op.snapshot.status = OperationStatus::Cancelled;
                                            op.snapshot.message = format!("Cancelled ({err})");
                                        }
                                        Err(ref err) => {
                                            op.snapshot.status = OperationStatus::Failed;
                                            let err_txt = err.to_string();
                                            op.snapshot.message.clone_from(&err_txt);
                                            op.snapshot.error = Some(err_txt.clone());
                                            push_bounded_log(&mut op.snapshot.log_lines, err_txt);
                                        }
                                    }
                                    op.snapshot.clone()
                                })
                        };

                        if let Some(s) = final_snap {
                            let succeeded = s.status == OperationStatus::Completed;
                            let _ = event_worker.send(OperationEvent::Updated(s));
                            if succeeded {
                                let _ = event_worker.send(OperationEvent::BackendMutated(bk_kind));
                            }
                        }
                    },
                }
            }
        });

        (
            Self {
                state,
                backends,
                worker_tx,
                event_tx,
                worker_handle: Arc::new(Mutex::new(Some(join_handle))),
            },
            event_rx,
        )
    }

    pub fn enqueue(
        &self,
        title: String,
        backend: BackendKind,
        mutation: BackendMutation,
    ) -> Result<OperationId, AppCenterError> {
        let Some(bk) = self.backends.get(&backend) else {
            return Err(AppCenterError::BackendUnavailable(format!(
                "Backend '{}' is not registered",
                backend.display_label()
            )));
        };
        if !bk.is_available() {
            return Err(AppCenterError::BackendUnavailable(format!(
                "Backend '{}' is not available on this OS",
                backend.display_label()
            )));
        }

        let snap = {
            let mut guard = self.state.lock().unwrap_or_else(|e| e.into_inner());
            let id = guard.next_id;
            guard.next_id += 1;
            let snapshot = OperationSnapshot {
                id,
                title,
                backend,
                mutation,
                status: OperationStatus::Pending,
                progress: ProgressMode::Indeterminate,
                message: "Queued...".to_string(),
                can_cancel: true,
                error: None,
                log_lines: Vec::new(),
            };
            guard.ops.push(ManagedOp {
                snapshot: snapshot.clone(),
                cancel_token: CancelToken::new(),
            });
            guard.pending_queue.push_back(id);
            snapshot
        };

        let id = snap.id;
        let _ = self.event_tx.send(OperationEvent::Updated(snap));
        let _ = self.worker_tx.send(WorkerSignal::Wake);
        Ok(id)
    }

    pub fn cancel(&self, id: OperationId) -> Result<(), AppCenterError> {
        let cancelled_pending = {
            let mut guard = self.state.lock().unwrap_or_else(|e| e.into_inner());
            let Some(pos) = guard.ops.iter().position(|o| o.snapshot.id == id) else {
                return Ok(());
            };
            if guard.ops[pos].snapshot.status.is_terminal() {
                return Ok(());
            }
            if !guard.ops[pos].snapshot.can_cancel {
                return Err(AppCenterError::CancellationUnsafe);
            }

            guard.ops[pos].cancel_token.try_request_cancel()?;
            if guard.ops[pos].snapshot.status == OperationStatus::Pending {
                guard.ops[pos].snapshot.status = OperationStatus::Cancelled;
                guard.ops[pos].snapshot.can_cancel = false;
                guard.ops[pos].snapshot.message = "Cancelled before starting.".to_string();
                let snap_clone = guard.ops[pos].snapshot.clone();
                guard.pending_queue.retain(|&qid| qid != id);
                Some(snap_clone)
            } else {
                guard.ops[pos].snapshot.message = "Cancelling...".to_string();
                None
            }
        };

        if let Some(snap) = cancelled_pending {
            let _ = self.event_tx.send(OperationEvent::Updated(snap));
        }
        Ok(())
    }

    pub fn has_non_cancellable_active(&self) -> bool {
        let guard = self.state.lock().unwrap_or_else(|e| e.into_inner());
        guard
            .ops
            .iter()
            .any(|o| !o.snapshot.status.is_terminal() && !o.snapshot.can_cancel)
    }

    pub fn cancel_all_cancellable(&self) {
        let ids: Vec<OperationId> = {
            let guard = self.state.lock().unwrap_or_else(|e| e.into_inner());
            guard
                .ops
                .iter()
                .filter(|o| !o.snapshot.status.is_terminal() && o.snapshot.can_cancel)
                .map(|o| o.snapshot.id)
                .collect()
        };
        for id in ids {
            let _ = self.cancel(id);
        }
    }

    pub fn snapshots(&self) -> Vec<OperationSnapshot> {
        let guard = self.state.lock().unwrap_or_else(|e| e.into_inner());
        guard.ops.iter().map(|o| o.snapshot.clone()).collect()
    }

    pub fn shutdown(&self) {
        let _ = self.worker_tx.send(WorkerSignal::Shutdown);
        let handle = self
            .worker_handle
            .lock()
            .unwrap_or_else(|e| e.into_inner())
            .take();
        if let Some(h) = handle {
            if h.thread().id() != thread::current().id() {
                let _ = h.join();
            }
        }
    }
}
