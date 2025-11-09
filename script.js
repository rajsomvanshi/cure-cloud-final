 

 
const API_BASE_URL = 'http://localhost:18080/api';

 
let conditionChart = null;

 

 
function showStatus(message, type = 'info') {
    const statusElement = document.getElementById('statusMessage');
    statusElement.textContent = message;
    statusElement.className = `status-message ${type}`;
    statusElement.style.display = 'block';
    
    
    setTimeout(() => {
        statusElement.style.display = 'none';
    }, 5000);
}

/**
 * Show/hide loading overlay
 */
function toggleLoading(show) {
    const loadingOverlay = document.getElementById('loadingOverlay');
    loadingOverlay.style.display = show ? 'flex' : 'none';
}

/**
 * Show/hide loading state on submit button
 */
function toggleSubmitButton(loading) {
    const submitBtn = document.getElementById('submitBtn');
    const btnText = submitBtn.querySelector('.btn-text');
    const btnLoading = submitBtn.querySelector('.btn-loading');
    
    if (loading) {
        btnText.style.display = 'none';
        btnLoading.style.display = 'inline';
        submitBtn.disabled = true;
    } else {
        btnText.style.display = 'inline';
        btnLoading.style.display = 'none';
        submitBtn.disabled = false;
    }
}

 

 
async function fetchPatients() {
    try {
        const response = await fetch(`${API_BASE_URL}/patients`);
        
        if (!response.ok) {
            throw new Error(`HTTP error! status: ${response.status}`);
        }
        
        const patients = await response.json();
        return patients;
    } catch (error) {
        console.error('Error fetching patients:', error);
        showStatus('Failed to load patient data. Please check if the backend server is running.', 'error');
        return [];
    }
}

 
async function createPatient(patientData) {
    try {
        const response = await fetch(`${API_BASE_URL}/patients`, {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json',
            },
            body: JSON.stringify(patientData)
        });
        
        if (!response.ok) {
            throw new Error(`HTTP error! status: ${response.status}`);
        }
        
        const newPatient = await response.json();
        return newPatient;
    } catch (error) {
        console.error('Error creating patient:', error);
        throw error;
    }
}

 
async function uploadPatientFile(patientId, file) {
    try {
        const formData = new FormData();
        formData.append('file', file);
        
        const response = await fetch(`${API_BASE_URL}/patients/${patientId}/upload`, {
            method: 'POST',
            body: formData
        });
        
        if (!response.ok) {
            throw new Error(`HTTP error! status: ${response.status}`);
        }
        
        const result = await response.json();
        return result;
    } catch (error) {
        console.error('Error uploading file:', error);
        throw error;
    }
}

 

 
function displayPatients(patients) {
    const patientList = document.getElementById('patientList');
    const patientCount = document.getElementById('patientCount');
    
    
    patientCount.textContent = `${patients.length} patient${patients.length !== 1 ? 's' : ''}`;
    
    if (patients.length === 0) {
        patientList.innerHTML = `
            <div class="no-patients">
                <p>No patients found. Add your first patient using the form above!</p>
            </div>
        `;
        return;
    }
    
    
    patientList.innerHTML = patients.map(patient => `
        <div class="patient-card">
            <div class="patient-header">
                <div class="patient-name">${escapeHtml(patient.name)}</div>
                <div class="patient-id">ID: ${patient.id}</div>
            </div>
            <div class="patient-details">
                <div class="patient-detail">
                    <span class="detail-label">Date of Birth:</span>
                    <span class="detail-value">${escapeHtml(patient.dob)}</span>
                </div>
                <div class="patient-detail">
                    <span class="detail-label">Condition:</span>
                    <span class="detail-value">${escapeHtml(patient.condition)}</span>
                </div>
                ${patient.image_url ? `
                    <div class="patient-image">
                        <a href="${escapeHtml(patient.image_url)}" target="_blank" class="image-link">
                            📎 View Medical File
                        </a>
                    </div>
                ` : ''}
            </div>
        </div>
    `).join('');
}

 
function updateChart(patients) {
    const ctx = document.getElementById('conditionChart').getContext('2d');
    
    
    const conditionCounts = {};
    patients.forEach(patient => {
        const condition = patient.condition || 'Unknown';
        conditionCounts[condition] = (conditionCounts[condition] || 0) + 1;
    });
    
    
    const conditions = Object.keys(conditionCounts);
    const counts = Object.values(conditionCounts);
    
    
    const colors = [
        '#667eea', '#764ba2', '#f093fb', '#f5576c',
        '#4facfe', '#00f2fe', '#43e97b', '#38f9d7',
        '#fa709a', '#fee140', '#a8edea', '#fed6e3'
    ];
    
    
    if (conditionChart) {
        conditionChart.destroy();
    }
    
    
    conditionChart = new Chart(ctx, {
        type: 'bar',
        data: {
            labels: conditions,
            datasets: [{
                label: 'Number of Patients',
                data: counts,
                backgroundColor: colors.slice(0, conditions.length),
                borderColor: colors.slice(0, conditions.length).map(color => 
                    color.replace('rgb', 'rgba').replace(')', ', 0.8)')
                ),
                borderWidth: 2,
                borderRadius: 8,
                borderSkipped: false,
            }]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            plugins: {
                title: {
                    display: true,
                    text: 'Patients by Medical Condition',
                    font: {
                        size: 16,
                        weight: 'bold'
                    },
                    color: '#2c3e50'
                },
                legend: {
                    display: false
                }
            },
            scales: {
                y: {
                    beginAtZero: true,
                    ticks: {
                        stepSize: 1,
                        color: '#7f8c8d'
                    },
                    grid: {
                        color: '#ecf0f1'
                    }
                },
                x: {
                    ticks: {
                        color: '#7f8c8d',
                        maxRotation: 45
                    },
                    grid: {
                        display: false
                    }
                }
            },
            animation: {
                duration: 1000,
                easing: 'easeOutQuart'
            }
        }
    });
}

/**
 * Refresh patient data and update UI
 */
async function refreshPatientData() {
    try {
        toggleLoading(true);
        const patients = await fetchPatients();
        displayPatients(patients);
        updateChart(patients);
        showStatus('Patient data refreshed successfully!', 'success');
    } catch (error) {
        showStatus('Failed to refresh patient data.', 'error');
    } finally {
        toggleLoading(false);
    }
}

 

 
async function handleFormSubmit(event) {
    event.preventDefault();
    
    const form = event.target;
    const formData = new FormData(form);
    
    
    const patientData = {
        name: formData.get('name').trim(),
        dob: formData.get('dob'),
        condition: formData.get('condition').trim()
    };
    
    const file = formData.get('file');
    
    
    if (!patientData.name || !patientData.dob || !patientData.condition) {
        showStatus('Please fill in all required fields.', 'error');
        return;
    }
    
    try {
        toggleSubmitButton(true);
        toggleLoading(true);
        
        
        showStatus('Creating patient record...', 'info');
        const newPatient = await createPatient(patientData);
        
        
        if (file && file.size > 0) {
            showStatus('Uploading medical file...', 'info');
            await uploadPatientFile(newPatient.id, file);
        }
        
        
        form.reset();
        
        
        await refreshPatientData();
        
        showStatus('Patient added successfully!', 'success');
        
    } catch (error) {
        console.error('Error adding patient:', error);
        showStatus('Failed to add patient. Please try again.', 'error');
    } finally {
        toggleSubmitButton(false);
        toggleLoading(false);
    }
}

 

 
function escapeHtml(text) {
    const div = document.createElement('div');
    div.textContent = text;
    return div.innerHTML;
}

 

 
async function init() {
    try {
        
        const form = document.getElementById('patientForm');
        form.addEventListener('submit', handleFormSubmit);
        
        
        const refreshBtn = document.getElementById('refreshBtn');
        refreshBtn.addEventListener('click', refreshPatientData);
        
        
        await refreshPatientData();
        
        console.log('CureCloud application initialized successfully!');
        
    } catch (error) {
        console.error('Failed to initialize application:', error);
        showStatus('Failed to initialize application. Please refresh the page.', 'error');
    }
}

 

 
document.addEventListener('DOMContentLoaded', init);
