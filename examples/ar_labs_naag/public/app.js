(function () {
  const grid = document.getElementById('projects-grid');
  const filterBtns = document.querySelectorAll('.filter-btn');
  const liveTimeEl = document.getElementById('live-time');
  const form = document.getElementById('contact-form');
  const feedback = document.getElementById('form-feedback');
  const submitBtn = document.getElementById('submit-btn');

  let allProjects = [];
  let activeCategory = 'All';

  function escapeHtml(str) {
    return String(str)
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;');
  }

  function renderProjects() {
    const items = activeCategory === 'All'
      ? allProjects
      : allProjects.filter(p => p.category === activeCategory);

    if (!items.length) {
      grid.innerHTML = '<div class="loading-state">No projects found in this category.</div>';
      return;
    }

    grid.innerHTML = items.map(p => `
      <article class="project-card">
        <div>
          <div class="card-top">
            <span class="card-cat">${escapeHtml(p.category)}</span>
            <span class="card-badge">${escapeHtml(p.badge)}</span>
          </div>
          <h3>${escapeHtml(p.title)}</h3>
          <p>${escapeHtml(p.summary)}</p>
        </div>
        <div class="stack-list">
          ${(p.stack || []).map(tag => `<span class="stack-tag">${escapeHtml(tag)}</span>`).join('')}
        </div>
      </article>
    `).join('');
  }

  filterBtns.forEach(btn => {
    btn.addEventListener('click', () => {
      filterBtns.forEach(b => b.classList.remove('active'));
      btn.classList.add('active');
      activeCategory = btn.getAttribute('data-category') || 'All';
      renderProjects();
    });
  });

  async function loadDashboard() {
    try {
      const [projRes, statusRes] = await Promise.all([
        fetch('/api/projects'),
        fetch('/api/status')
      ]);
      const projData = await projRes.json();
      const statusData = await statusRes.json();

      if (projData && Array.isArray(projData.projects)) {
        allProjects = projData.projects;
        renderProjects();
      }
      if (statusData && statusData.server_time && liveTimeEl) {
        liveTimeEl.textContent = statusData.server_time;
      }
    } catch (err) {
      grid.innerHTML = '<div class="loading-state">Failed to load projects from Naag backend.</div>';
    }
  }

  if (form) {
    form.addEventListener('submit', async (e) => {
      e.preventDefault();
      submitBtn.disabled = true;
      feedback.className = 'form-feedback';
      feedback.textContent = 'Sending to Naag backend...';

      const payload = {
        name: form.name.value.trim(),
        email: form.email.value.trim(),
        message: form.message.value.trim()
      };

      try {
        const res = await fetch('/api/contact', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(payload)
        });
        const data = await res.json();
        feedback.className = 'form-feedback ok';
        feedback.textContent = data.message || 'Message received!';
        form.reset();
      } catch (err) {
        feedback.className = 'form-feedback err';
        feedback.textContent = 'Could not reach Naag backend.';
      } finally {
        submitBtn.disabled = false;
      }
    });
  }

  loadDashboard();
})();
